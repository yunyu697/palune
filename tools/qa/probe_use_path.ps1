# 使用路径验收：在独立隐藏桌面上跑「启动 → 打开文件 → 全屏进出 → 置顶 → 关窗」，
# 记录窗口就绪耗时、几何变化、退出码与崩溃转储。全程不占交互桌面、不弹窗。
#
# 用法（PowerShell 7）：
#   pwsh -NoProfile -File tools/qa/probe_use_path.ps1
#   pwsh -NoProfile -File tools/qa/probe_use_path.ps1 -NoMedia
#   pwsh -NoProfile -File tools/qa/probe_use_path.ps1 -UiAction toggleAlwaysOnTop
# 结果写到 qa/runtime/usepath/result.json。退出码 0 且 crashFiles 为空才算通过。
param([switch]$NoMedia, [switch]$StopFirst, [switch]$MinimizeTest, [switch]$SecondInstance, [string]$UiAction = '', [string]$Exe = '')

$ErrorActionPreference = 'Stop'

$cs = @'
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public static class H {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct STARTUPINFO {
        public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2; public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CreateDesktopW(string name, IntPtr dev, IntPtr dm, int flags, uint access, IntPtr sa);
    [DllImport("user32.dll", SetLastError = true)] public static extern bool CloseDesktop(IntPtr d);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit,
        uint flags, IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll")] public static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")] public static extern bool GetExitCodeProcess(IntPtr h, out uint code);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll")] public static extern bool TerminateProcess(IntPtr h, uint code);
    [DllImport("user32.dll")] public static extern bool EnumDesktopWindows(IntPtr d, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern uint MapVirtualKeyW(uint code, uint mapType);
    [DllImport("user32.dll", EntryPoint="GetWindowLongPtrW")] public static extern IntPtr GetWindowLongPtr(IntPtr h, int index);

    public static string Title(IntPtr h) { var sb = new StringBuilder(512); GetWindowTextW(h, sb, sb.Capacity); return sb.ToString(); }
    public static string Cls(IntPtr h) { var sb = new StringBuilder(256); GetClassNameW(h, sb, sb.Capacity); return sb.ToString(); }
    public class Win { public IntPtr H; public uint Pid; public string Title; public string Cls; public bool Visible; public int W; public int Ht; }
    public static List<Win> DesktopWindows(IntPtr desk) {
        var list = new List<Win>();
        EnumDesktopWindows(desk, (h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            RECT r; GetWindowRect(h, out r);
            list.Add(new Win { H = h, Pid = p, Title = Title(h), Cls = Cls(h), Visible = IsWindowVisible(h), W = r.Right - r.Left, Ht = r.Bottom - r.Top });
            return true;
        }, IntPtr.Zero);
        return list;
    }
    public static bool Key(IntPtr h, int vk) {
        uint scan = MapVirtualKeyW((uint)vk, 0);
        bool a = PostMessage(h, 0x0100, (IntPtr)vk, (IntPtr)(1 | ((int)scan << 16)));
        bool b = PostMessage(h, 0x0101, (IntPtr)vk, (IntPtr)(1u | ((uint)scan << 16) | (1u << 30) | (1u << 31)));
        return a && b;
    }
}
'@
Add-Type -TypeDefinition $cs -ReferencedAssemblies @("System.Runtime", "System.Collections", "System.Threading")

$root = Split-Path (Split-Path $PSScriptRoot)
if ($Exe -eq '') { $Exe = Join-Path $root 'build\Release\Palune.exe' }
$media = Join-Path $root 'qa\runtime\media\resume-60s.mp4'
$cfg = Join-Path $env:TEMP ('palune-usepath-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $cfg | Out-Null
$env:PALUNE_CONFIG_DIR = $cfg
$outDir = Join-Path $root 'qa\runtime\usepath'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$deskName = 'PaluneUsePath'
$desk = [H]::CreateDesktopW($deskName, [IntPtr]::Zero, [IntPtr]::Zero, 0, 0x000F01FF, [IntPtr]::Zero)
if ($desk -eq [IntPtr]::Zero) { throw "CreateDesktop 失败：$([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }

$si = New-Object H+STARTUPINFO
$si.cb = [Runtime.InteropServices.Marshal]::SizeOf([type][H+STARTUPINFO])
$si.lpDesktop = $deskName
$pi = New-Object H+PROCESS_INFORMATION
$cmd = if ($NoMedia) { "`"$Exe`"" } else { "`"$Exe`" --open `"$media`"" }
if ($UiAction -ne '') { $cmd += " --ui-actions $UiAction" }
$sw = [Diagnostics.Stopwatch]::StartNew()
$ok = [H]::CreateProcessW($Exe, $cmd, [IntPtr]::Zero, [IntPtr]::Zero, $false, 0x08000000, [IntPtr]::Zero, (Split-Path $Exe), [ref]$si, [ref]$pi)
if (-not $ok) { throw "CreateProcess 失败：$([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }

$tWindow = $null
$overlay = $null
for ($i = 0; $i -lt 600; $i++) {
    Start-Sleep -Milliseconds 25
    $wins = [H]::DesktopWindows($desk) | Where-Object {
        $_.Pid -eq $pi.dwProcessId -and $_.Visible -and $_.W -gt 800 -and $_.Ht -gt 500 -and
        $_.Title -like 'Palune*' -and $_.Title -notlike '*Video Surface*' -and $_.Title -notlike '*设置*'
    }
    if ($wins) { $overlay = $wins | Sort-Object { $_.W * $_.Ht } -Descending | Select-Object -First 1; $tWindow = $sw.ElapsedMilliseconds; break }
}
$report = [ordered]@{ exe = $Exe; media = if ($NoMedia) { '' } else { $media }; cfg = $cfg; windowReadyMs = $tWindow; windowTitle = if ($overlay) { $overlay.Title } else { $null } }

function RectOf([IntPtr]$h) { $r = New-Object H+RECT; [void][H]::GetWindowRect($h, [ref]$r); return "$($r.Left),$($r.Top) $($r.Right-$r.Left)x$($r.Bottom-$r.Top)" }

if ($overlay) {
    $report.normalRect = RectOf $overlay.H
    $report.normalClass = $overlay.Cls
    Start-Sleep -Milliseconds 3000
    [void][H]::Key($overlay.H, 0x7A)   # F11 进入全屏
    Start-Sleep -Milliseconds 1200
    $report.fullscreenRect = RectOf $overlay.H
    [void][H]::Key($overlay.H, 0x7A)   # F11 退出全屏
    Start-Sleep -Milliseconds 1200
    $report.restoreRect = RectOf $overlay.H
    $report.titleAfterLoad = [H]::Title($overlay.H)

    if ($SecondInstance) {
        # 模拟用户双击第二个视频：同一配置目录再起一个进程，应转发给主实例后退出，
        # 主实例换成新文件，桌面上仍然只有这一个 Palune 实例。
        $media2 = Join-Path $root 'qa\runtime\media\testsrc2-720p.mp4'
        if (Test-Path $media2) {
            $si2 = New-Object H+STARTUPINFO
            $si2.cb = [Runtime.InteropServices.Marshal]::SizeOf([type][H+STARTUPINFO])
            $si2.lpDesktop = $deskName
            $pi2 = New-Object H+PROCESS_INFORMATION
            $cmd2 = "`"$Exe`" --open `"$media2`""
            $ok2 = [H]::CreateProcessW($Exe, $cmd2, [IntPtr]::Zero, [IntPtr]::Zero, $false, 0x08000000,
                                       [IntPtr]::Zero, (Split-Path $Exe), [ref]$si2, [ref]$pi2)
            if ($ok2) {
                $w2 = [H]::WaitForSingleObject($pi2.hProcess, 8000)
                $code2 = 0
                [void][H]::GetExitCodeProcess($pi2.hProcess, [ref]$code2)
                $report.secondInstanceExited = ($w2 -eq 0)
                $report.secondInstanceExitHex = ('0x{0:X8}' -f ([uint32]$code2))
                if ($w2 -ne 0) { [void][H]::TerminateProcess($pi2.hProcess, 0) }
                [H]::CloseHandle($pi2.hProcess) | Out-Null
                [H]::CloseHandle($pi2.hThread) | Out-Null

                $title2 = ''
                for ($j = 0; $j -lt 200; $j++) {
                    Start-Sleep -Milliseconds 50
                    $title2 = [H]::Title($overlay.H)
                    if ($title2 -like '*testsrc2-720p*') { break }
                }
                $report.titleAfterSecondOpen = $title2
                $report.primaryAlive = [bool](Get-Process -Id $pi.dwProcessId -ErrorAction SilentlyContinue)
                $report.paluneWindowPids = @([H]::DesktopWindows($desk) |
                    Where-Object { $_.Title -like 'Palune*' } |
                    ForEach-Object { $_.Pid } | Sort-Object -Unique)
                $report.forwardedLog = [bool](Select-String -Path (Join-Path $cfg 'logs\palune.log') -Pattern '外部打开请求|打开请求已转发' -ErrorAction SilentlyContinue)
            }
        } else {
            $report.secondInstanceError = '缺少 testsrc2-720p.mp4'
        }
    }

    if ($MinimizeTest) {
        # 最小化 → 还原：走系统命令，验证覆盖窗与视频子窗一起收起、还原后几何不变。
        [void][H]::PostMessage($overlay.H, 0x0112, [IntPtr]0xF020, [IntPtr]::Zero)  # SC_MINIMIZE
        Start-Sleep -Milliseconds 900
        $report.iconicAfterMinimize = [H]::IsIconic($overlay.H)
        [void][H]::PostMessage($overlay.H, 0x0112, [IntPtr]0xF120, [IntPtr]::Zero)  # SC_RESTORE
        Start-Sleep -Milliseconds 1200
        $report.iconicAfterRestore = [H]::IsIconic($overlay.H)
        $report.restoreAfterMinimizeRect = RectOf $overlay.H
    }

    if ($UiAction -ne '') {
        # 走 --ui-actions 直接调用 win.action()，避免合成 Ctrl 键在 PostMessage 下不更新修饰键状态。
        Start-Sleep -Milliseconds 2500
        $ex = [H]::GetWindowLongPtr($overlay.H, -20).ToInt64()
        $report.topmostOn = (($ex -band 0x8) -ne 0)
        $report.alwaysOnTopInLog = [bool](Select-String -Path (Join-Path $cfg 'logs\palune.log') -Pattern '窗口置顶' -ErrorAction SilentlyContinue)
    }
    if ($StopFirst) { [void][H]::Key($overlay.H, 0x53); Start-Sleep -Milliseconds 800 }
    [void][H]::PostMessage($overlay.H, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)  # WM_CLOSE
}

$exited = [H]::WaitForSingleObject($pi.hProcess, 10000)
$exitCode = 0
[void][H]::GetExitCodeProcess($pi.hProcess, [ref]$exitCode)
$report.hungOnClose = ($exited -ne 0)
if ($exited -ne 0) { [void][H]::TerminateProcess($pi.hProcess, 0); $exitCode = -999 }
$report.exitCode = $exitCode
$report.exitCodeHex = if ($exitCode -ge 0) { '0x{0:X8}' -f ([uint32]$exitCode) } else { 'n/a' }
$report.crashFiles = @(Get-ChildItem (Join-Path $cfg 'crashes') -Filter 'crash-*.json' -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name)
$report.processLeft = [bool](Get-Process -Id $pi.dwProcessId -ErrorAction SilentlyContinue)
$log = Join-Path $cfg 'logs\palune.log'
$report.logExists = Test-Path $log
if ($report.logExists) {
    $lines = Get-Content $log
    $report.logErrorCount = ($lines | Select-String '\[ERROR\]').Count
    $report.logWarnCount = ($lines | Select-String '\[WARN\]').Count
    $report.fileLoaded = [bool]($lines | Select-String '文件已加载')
    $report.errorLines = @($lines | Select-String '\[ERROR\]' | ForEach-Object { $_.Line })
}

[H]::CloseHandle($pi.hProcess) | Out-Null
[H]::CloseHandle($pi.hThread) | Out-Null
[H]::CloseDesktop($desk) | Out-Null

$path = Join-Path $outDir 'result.json'
$report | ConvertTo-Json -Depth 5 | Set-Content -Path $path -Encoding UTF8
$report | ConvertTo-Json -Depth 5
if ($exitCode -ne 0) { exit 1 }
