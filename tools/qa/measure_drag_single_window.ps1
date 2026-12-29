# 单窗拖拽不变量（T-73 收口版，接 4.9.0-beta1 起的单窗渲染管线）。
#
# 为什么推倒重写：上一版判据是「视频窗.x − 覆盖窗.x 偏离基线 ≥2px」——它测的是**两个顶层窗**
# 被 DWM 分别合成时的相对位移。T-74 把画面画进同一窗口之后，视频窗这个对象已经不存在，
# 上一版在现役构建上直接报「找不到视频窗」退出 2：判据本身死了，留着只会挡住后续每条取证。
#
# 现役架构下的判据（三条，全部来自现场读数，不靠肉眼）：
#   A 结构不变量：播放中同进程顶层可见窗**恰好 1 个**。≥2 记红——说明画面又跑回独立窗了，
#     那条老裂缝会原样回来。这条对 4.8.1（双窗）必然见红，是本台架的红证。
#   B 跟随不变量：搬窗 N 步，每一步回读窗口矩形都必须落在目标位（±1px）。搬不动、被应用
#     自己的几何缓存盖回、或行程不足以判定，一律不许判绿。
#   C 像素不变量（-Media 给了才跑）：每步搬完抓窗内视频区，数颜色种类 <8 记红——搬窗期间
#     画面定格成纯色/黑洞就是这个样子。抓屏不可用（锁屏、无桌面）时**不判绿**，退出 2 并
#     写清「C 未取证」，绝不拿「没测到」冒充「没问题」。
#
# 用法：
#   pwsh -NoProfile -File tools\qa\measure_drag_single_window.ps1 -SelfTest
#   pwsh -NoProfile -File tools\qa\measure_drag_single_window.ps1 -Exe <exe> -Media <mp4> [-OutDir D:\palune-qa\t73b]
#
# 退出码：0=三条判据都绿；1=有判据红；2=台架/环境不成立（窗没起来、搬不动、抓不到屏）
param(
    [string]$Exe = '',
    [string]$Media = '',
    [string]$OutDir = 'D:\palune-qa\t73b',
    [int]$Steps = 24,
    [int]$StepPx = 8,
    [int]$StepDelayMs = 60,
    [int]$SettleMs = 2500,
    [int]$WindowW = 420,
    [int]$WindowH = 300,
    [int]$WindowX = 24,
    [int]$WindowY = 24,
    [int]$MinColors = 8,
    [int]$FollowTolPx = 1,
    [switch]$SelfTest
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public class DragW32
{
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }

    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder sb, int n);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);

    public delegate bool EnumProc(IntPtr h, IntPtr p);

    public static string Title(IntPtr h) { var sb = new StringBuilder(256); GetWindowTextW(h, sb, 256); return sb.ToString(); }
    public static string Cls(IntPtr h) { var sb = new StringBuilder(256); GetClassNameW(h, sb, 256); return sb.ToString(); }

    // 同进程顶层可见窗：只认「像窗口」的那些（≥200×150），菜单、提示、拖影这类小 popup 不算。
    public static List<IntPtr> TopLevel(uint want)
    {
        var list = new List<IntPtr>();
        EnumWindows(delegate(IntPtr h, IntPtr p)
        {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid != want || !IsWindowVisible(h)) return true;
            RECT r; if (!GetWindowRect(h, out r)) return true;
            if ((r.R - r.L) >= 200 && (r.B - r.T) >= 150) list.Add(h);
            return true;
        }, IntPtr.Zero);
        list.Sort(delegate(IntPtr a, IntPtr b) { return a.ToInt64().CompareTo(b.ToInt64()); });
        return list;
    }

    public static string Describe(uint pid)
    {
        var sb = new StringBuilder();
        int n = 0;
        foreach (IntPtr h in TopLevel(pid))
        {
            RECT r; GetWindowRect(h, out r);
            if (n > 0) sb.Append(",");
            sb.AppendFormat("{{\"title\":\"{0}\",\"class\":\"{1}\",\"rect\":\"{2},{3} {4}x{5}\"}}",
                Title(h).Replace("\"", "'"), Cls(h).Replace("\"", "'"), r.L, r.T, r.R - r.L, r.B - r.T);
            n++;
        }
        return "[" + sb.ToString() + "]";
    }

    public static string Move(IntPtr h, int x, int y, int w, int hh)
    {
        SetWindowPos(h, IntPtr.Zero, x, y, w, hh, 0x0004 /*NOZORDER*/ | 0x0010 /*NOACTIVATE*/);
        RECT r; GetWindowRect(h, out r);
        return string.Format("{{\"x\":{0},\"y\":{1},\"w\":{2},\"h\":{3}}}", r.L, r.T, r.R - r.L, r.B - r.T);
    }
}
"@

# 不感知 DPI 的进程里 GetWindowRect 与 CopyFromScreen 落在两套坐标上，裁出来是壁纸色（T-84 栽过）。
[void][DragW32]::SetProcessDpiAwarenessContext([IntPtr](-4))

# ---------- 判据 C 的评分器：数颜色种类 ----------
# 缩到 64×36 再数色：够看出「有画面 vs 一片纯色」，又不会被编码噪点放大成误判。
function Get-ColorCount {
    param([System.Drawing.Bitmap]$Bitmap)
    $small = New-Object System.Drawing.Bitmap 64, 36
    $g = [System.Drawing.Graphics]::FromImage($small)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.DrawImage($Bitmap, 0, 0, 64, 36)
    $g.Dispose()
    $seen = @{}
    for ($y = 0; $y -lt 36; $y++) {
        for ($x = 0; $x -lt 64; $x++) {
            $c = $small.GetPixel($x, $y)
            $seen[('{0},{1},{2}' -f $c.R, $c.G, $c.B)] = 1
        }
    }
    $small.Dispose()
    return $seen.Count
}

# ---------- 自检：先证明评分器会红，再说它能判绿 ----------
if ($SelfTest) {
    $fail = @()

    $blank = New-Object System.Drawing.Bitmap 160, 90
    $g = [System.Drawing.Graphics]::FromImage($blank)
    $g.Clear([System.Drawing.Color]::Black)
    $g.Dispose()
    $nBlank = Get-ColorCount -Bitmap $blank
    $blank.Dispose()
    if ($nBlank -ge $MinColors) { $fail += "全黑图数出 $nBlank 色（阈值 $MinColors），评分器对「洞里没画面」不敏感" }

    $rich = New-Object System.Drawing.Bitmap 160, 90
    $g = [System.Drawing.Graphics]::FromImage($rich)
    $g.Clear([System.Drawing.Color]::FromArgb(20, 22, 30))
    $rnd = New-Object System.Random 7
    for ($i = 0; $i -lt 160; $i++) {
        $b = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, $rnd.Next(256), $rnd.Next(256), $rnd.Next(256)))
        $g.FillRectangle($b, $rnd.Next(150), $rnd.Next(80), $rnd.Next(6) + 2, $rnd.Next(6) + 2)
        $b.Dispose()
    }
    $g.Dispose()
    $nRich = Get-ColorCount -Bitmap $rich
    $rich.Dispose()
    if ($nRich -lt $MinColors) { $fail += "彩色图只数出 $nRich 色（阈值 $MinColors），评分器会把有画面判成洞" }

    Write-Host ("自检：全黑 {0} 色（应 <{1}）／彩色 {2} 色（应 ≥{1}）" -f $nBlank, $MinColors, $nRich)
    if ($fail.Count -gt 0) {
        foreach ($f in $fail) { Write-Host "自检红：$f" }
        exit 1
    }
    Write-Host '自检绿：评分器对「纯色洞」与「有画面」两边都分得开'
    exit 0
}

if ([string]::IsNullOrWhiteSpace($Exe)) {
    Write-Host '台架红：没给 -Exe（只想验评分器请用 -SelfTest）'
    exit 2
}
if (-not (Test-Path -LiteralPath $Exe)) { Write-Host "台架红：找不到 exe $Exe"; exit 2 }
if ($Media -ne '' -and -not (Test-Path -LiteralPath $Media)) { Write-Host "台架红：找不到媒体 $Media"; exit 2 }
if (-not (Test-Path -LiteralPath $OutDir)) { [IO.Directory]::CreateDirectory($OutDir) | Out-Null }

# ---------- 起进程 ----------
# 残留进程会咬住 palune.log 并挡单实例，先清干净
Get-Process Palune -ErrorAction SilentlyContinue | ForEach-Object { try { $_.Kill() } catch { } }
Start-Sleep -Milliseconds 1500

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$configDir = Join-Path $OutDir "config-$stamp"
[IO.Directory]::CreateDirectory($configDir) | Out-Null
# 窗几何预置进 settings.toml：这台机屏幕只有 640×480 的可用区，靠 SetWindowPos 硬搬会被
# Qt 的几何缓存盖回，读数就成了搬窗产物而不是拖拽产物。
$settingsText = @"
# Palune 配置文件（M1 起格式冻结，未知键会保留）
[window]
x = $WindowX
y = $WindowY
width = $WindowW
height = $WindowH
"@
[IO.File]::WriteAllText((Join-Path $configDir 'settings.toml'), $settingsText, (New-Object System.Text.UTF8Encoding($false)))

$env:PALUNE_CONFIG_DIR = $configDir
$argList = @()
if ($Media -ne '') { $argList += @('--open', $Media) }
$proc = Start-Process -FilePath $Exe -ArgumentList $argList -PassThru -WorkingDirectory (Split-Path -LiteralPath $Exe)
Write-Host "已启动 PID $($proc.Id)（$(Split-Path -Leaf $Exe)）"

$main = [IntPtr]::Zero
$deadline = (Get-Date).AddSeconds(40)
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 400
    $proc.Refresh()
    if ($proc.HasExited) { Write-Host "台架红：进程启动后退出（exit=$($proc.ExitCode)）"; exit 2 }
    if ($proc.MainWindowHandle -ne [IntPtr]::Zero) { $main = $proc.MainWindowHandle; break }
}
if ($main -eq [IntPtr]::Zero) { Write-Host '台架红：40s 内没拿到主窗'; exit 2 }
Start-Sleep -Milliseconds $SettleMs

# ---------- 判据 A：结构不变量 ----------
$windows = [DragW32]::Describe([uint32]$proc.Id)
$winCount = ($windows | ConvertFrom-Json).Count
Write-Host ("A 结构：播放中同进程顶层可见窗 {0} 个 → {1}" -f $winCount, $windows)

$violations = @()
if ($winCount -ne 1) {
    $violations += "A 红：画面跑回独立窗了（$winCount 个顶层可见窗）"
}

# ---------- 判据 B：跟随不变量 ----------
$r0 = [DragW32]::Move($main, $WindowX, $WindowY, $WindowW, $WindowH) | ConvertFrom-Json
Start-Sleep -Milliseconds 300
$screenW = [DragW32]::GetSystemMetrics(0)
$travel = [Math]::Min($Steps * $StepPx, [Math]::Max(0, $screenW - $WindowW - $WindowX - 4))
if ($travel -lt 40) {
    Write-Host ("台架红：屏幕可用行程只有 {0}px（窗宽 {1}），拖不出可判的位移，改用更小的 -WindowW" -f $travel, $WindowW)
    try { $proc.Kill() } catch { }
    exit 2
}

# 判据 C 的抓屏可用性：锁屏/无桌面时整屏全黑，这时绝不判绿
$screenOk = $false
$probe = New-Object System.Drawing.Bitmap 40, 40
try {
    $pg = [System.Drawing.Graphics]::FromImage($probe)
    $pts = @(
        @([Math]::Max(0, $screenW - 60), 20),
        @([Math]::Max(0, [int]($screenW / 2)), 20),
        @(20, 20)
    )
    $nonBlack = 0
    foreach ($p in $pts) {
        $pg.CopyFromScreen($p[0], $p[1], 0, 0, (New-Object System.Drawing.Size 40, 40))
        $c = $probe.GetPixel(20, 20)
        if ($c.R + $c.G + $c.B -gt 12) { $nonBlack++ }
    }
    $pg.Dispose()
    $screenOk = ($nonBlack -ge 2)
} catch {
    $screenOk = $false
} finally {
    $probe.Dispose()
}

$steps = [Math]::Max(4, [int]($travel / $StepPx))
$followBad = @()
$pixelBad = @()
$pixelChecked = 0
$shot = $null
if ($Media -ne '' -and $screenOk) { $shot = New-Object System.Drawing.Bitmap 160, 90 }

for ($i = 1; $i -le $steps; $i++) {
    $tx = $WindowX + $i * $StepPx
    $r = [DragW32]::Move($main, $tx, $WindowY, $WindowW, $WindowH) | ConvertFrom-Json
    Start-Sleep -Milliseconds $StepDelayMs
    $dx = [Math]::Abs($r.x - $tx)
    $dy = [Math]::Abs($r.y - $WindowY)
    if ($dx -gt $FollowTolPx -or $dy -gt $FollowTolPx) {
        $followBad += ('step {0}: 目标 {1},{2} 实到 {3},{4}' -f $i, $tx, $WindowY, $r.x, $r.y)
    }
    if ($null -ne $shot) {
        # 视频区取窗上半部，避开标题条与底条
        $sx = [Math]::Max(0, $r.x + 8)
        $sy = [Math]::Max(0, $r.y + 40)
        $sw = [Math]::Min(160, [Math]::Max(1, $r.w - 16))
        $sh = [Math]::Min(90, [Math]::Max(1, [int](($r.h - 60) * 0.6)))
        if ($sw -ge 8 -and $sh -ge 8) {
            $g2 = [System.Drawing.Graphics]::FromImage($shot)
            $g2.CopyFromScreen($sx, $sy, 0, 0, (New-Object System.Drawing.Size $sw, $sh))
            $g2.Dispose()
            $n = Get-ColorCount -Bitmap $shot
            $pixelChecked++
            if ($n -lt $MinColors) { $pixelBad += ('step {0}: 视频区只有 {1} 色（阈值 {2}）' -f $i, $n, $MinColors) }
        }
    }
}
if ($null -ne $shot) { $shot.Dispose() }

# 回程同样算跟随：只测单向的话，「去程跟、回程卡」这种半截缺陷会漏
for ($i = $steps - 1; $i -ge 0; $i--) {
    $tx = $WindowX + $i * $StepPx
    $r = [DragW32]::Move($main, $tx, $WindowY, $WindowW, $WindowH) | ConvertFrom-Json
    Start-Sleep -Milliseconds $StepDelayMs
    if ([Math]::Abs($r.x - $tx) -gt $FollowTolPx) {
        $followBad += ('back step {0}: 目标 {1} 实到 {2}' -f $i, $tx, $r.x)
    }
}

$windowsAfter = [DragW32]::Describe([uint32]$proc.Id)
$winCountAfter = ($windowsAfter | ConvertFrom-Json).Count
if ($winCountAfter -ne 1) { $violations += "A 红：搬窗之后出现 $winCountAfter 个顶层可见窗" }

if ($followBad.Count -gt 0) {
    $violations += ("B 红：{0}/{1} 步窗口没落在目标位（±{2}px）——第一条：{3}" -f $followBad.Count, ($steps * 2), $FollowTolPx, $followBad[0])
}
if ($Media -ne '' -and -not $screenOk) {
    $violations += 'C 未取证：抓不到屏（锁屏或无桌面会话），视频区像素这一次没有样本'
}
if ($pixelBad.Count -gt 0) {
    $violations += ("C 红：{0}/{1} 帧视频区是纯色（第一条：{2}）" -f $pixelBad.Count, $pixelChecked, $pixelBad[0])
}

$result = [ordered]@{
    exe           = (Split-Path -Leaf $Exe)
    media         = if ($Media -eq '') { '' } else { Split-Path -Leaf $Media }
    windows       = $windows
    windows_after = $windowsAfter
    steps         = $steps
    travel_px     = $travel
    follow_bad    = $followBad.Count
    pixel_checked = $pixelChecked
    pixel_bad     = $pixelBad.Count
    screen_ok     = $screenOk
    violations    = $violations
}
$json = $result | ConvertTo-Json -Depth 4
$outFile = Join-Path $OutDir ("drag-single-window-{0}.json" -f $stamp)
[IO.File]::WriteAllText($outFile, $json, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "读数落盘：$outFile"

try { $proc.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 800 } catch { }
if (-not $proc.HasExited) { try { $proc.Kill() } catch { } }

Write-Host ''
Write-Host ("读数：窗口 {0} 个；行程 {1}px／{2} 步；跟随越界 {3} 步；像素取样 {4} 帧（越界 {5} 帧）；抓屏可用={6}" -f `
    $winCount, $travel, $steps, $followBad.Count, $pixelChecked, $pixelBad.Count, $screenOk)

$hardRed = $violations | Where-Object { $_ -notmatch '未取证' }
if ($hardRed.Count -gt 0) {
    foreach ($v in $hardRed) { Write-Host "判据红：$v" }
    exit 1
}
if ($violations.Count -gt 0) {
    foreach ($v in $violations) { Write-Host "警告：$v" }
    Write-Host '台架红：有判据没取到证，这一轮不能算绿'
    exit 2
}
Write-Host '判据绿：单窗结构成立、搬窗全程跟得上、视频区每帧都有画面'
exit 0
