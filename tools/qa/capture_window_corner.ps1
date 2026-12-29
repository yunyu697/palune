# 窗口外框圆角的机侧判据（4.9.0-beta8 / T-84）。
#
# 为什么要有这个脚本：窗口弧由两种机制画——DWM（带抗锯齿）与 SetWindowRgn（二值掩码，
# 必带台阶）。`PALUNE_SHOT_RGN` 只能报"这一轮装没装 Region"，报不了"屏幕上那条弧滑不滑"，
# 而 Region 与 DWM 两条路都不改变 QML 场景，`--ui-capture` 也拍不到窗角（它只截客户区）。
# 所以角部只能靠**桌面像素**判：进程 DPI 感知 → 抓全屏 → 裁右上角 → 逐行看外侧边缘有没有中间色。
#
# 判据（因果，不看颜色数）：
#   装了 Region          → FAIL（二值掩码，圆角必带台阶，这是机制本身决定的）
#   没装 Region + DWM 圆角档 = ROUND/ROUNDSMALL → PASS（弧由合成器画，带抗锯齿）
#   没装 Region + 无圆角档 → FAIL（窗口就是直角，没有弧）
# 像素读数（角弧几行里有多少行边缘出现中间色）只作旁证打出来：它随窗面内容与背后桌面变，
# 同一台机实测颜色数 96～227、中间色行占比 0.53～0.90，拿它当判据会误判；要人眼确认就看角部图。
#
# 用法：
#   pwsh -NoProfile -File tools/qa/capture_window_corner.ps1 -Theme A -OutDir D:\palune-qa\t84b
#   pwsh -NoProfile -File tools/qa/capture_window_corner.ps1 -FullPng <已有全屏图> -RadiusLogical 8   # 复判旧帧
param(
    [string]$Exe = "",
    [ValidateSet("A", "B", "C")][string]$Theme = "A",
    [string]$Media = "D:\palune-qa\t28\media\e01.mp4",
    [string]$OutDir = "D:\palune-qa\t84b",
    [int]$WinW = 2000,
    [int]$WinH = 1400,
    [int]$WinX = 400,
    [int]$WinY = 240,
    [string]$FullPng = "",
    [int]$Dpi = 192,
    [int]$RadiusLogical = 8
)

$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class CornerW32 {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern int GetWindowRgn(IntPtr h, IntPtr rgn);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateRectRgn(int a, int b, int c, int d);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr o);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int attr, out int val, int size);
}
"@
# PER_MONITOR_AWARE_V2：不感知 DPI 的进程 GetWindowRect 与 CopyFromScreen 会落在两套坐标里，
# 裁出来是一片壁纸色，看着像"窗口不在那儿"（T-84 头两版探针栽在这里）。
[void][CornerW32]::SetProcessDpiAwarenessContext([IntPtr](-4))

# 只判角弧那几行；同时拿角弧下面的直边当同帧负对照——直边本来就是一步到位，
# 若连直边都数出中间色，说明窗面里本身有渐变（视频画面），这一帧的读数不可判。
function Measure-CornerArc {
    param([System.Drawing.Bitmap]$Bitmap, [int]$RadiusPx, [int]$N = 44, [int]$FromX = 18)

    $seen = @{}
    for ($y = 0; $y -lt $N; $y++) {
        for ($x = 0; $x -lt $N; $x++) {
            $c = $Bitmap.GetPixel($x, $y)
            $seen["$($c.R),$($c.G),$($c.B)"] = 1
        }
    }

    # 裁角坐标固定为 rect.R-36 / rect.T-4，所以窗顶落在 y=4，角弧占 y=4..(4+半径像素)；
    # 只看右半行（x≥FromX），左半行是窗面内容自己的渐变，与窗缘无关。
    $arcFrom = 4
    $arcTo = [Math]::Min($N - 1, $arcFrom + $RadiusPx)
    $ctlFrom = [Math]::Min($N - 1, $arcTo + 4)

    $arcRows = 0; $arcMid = 0; $arcSoft = 0
    $ctlRows = 0; $ctlMid = 0
    for ($y = 0; $y -lt $N; $y++) {
        if ($y -lt $arcFrom) { continue }
        $v = @()
        for ($x = 0; $x -lt $N; $x++) {
            $c = $Bitmap.GetPixel($x, $y)
            $v += [double]($c.R * 0.299 + $c.G * 0.587 + $c.B * 0.114)
        }
        $seg = $v[$FromX..($N - 1)]
        $hi = ($seg | Measure-Object -Maximum).Maximum
        $lo = ($seg | Measure-Object -Minimum).Minimum
        if ($hi - $lo -lt 24) { continue }        # 这一行没有足够落差，判不出软硬，不参与
        $mid = 0
        foreach ($t in $seg) {
            if ($t -gt $lo + 0.2 * ($hi - $lo) -and $t -lt $lo + 0.8 * ($hi - $lo)) { $mid++ }
        }
        if ($y -le $arcTo) {
            $arcRows++; $arcMid += $mid
            if ($mid -ge 1) { $arcSoft++ }
        }
        elseif ($y -ge $ctlFrom) { $ctlRows++; $ctlMid += $mid }
    }

    [pscustomobject]@{
        Distinct  = $seen.Count
        ArcRows   = $arcRows
        ArcMid    = $arcMid
        ArcSoft   = $arcSoft
        ArcSoftRatio = if ($arcRows -gt 0) { [double]$arcSoft / $arcRows } else { 0 }
        ArcPerRow = if ($arcRows -gt 0) { [double]$arcMid / $arcRows } else { 0 }
        CtlRows   = $ctlRows
        CtlMid    = $ctlMid
        CtlPerRow = if ($ctlRows -gt 0) { [double]$ctlMid / $ctlRows } else { 0 }
    }
}

$n = 44
$hwnd = [IntPtr]::Zero
$regionKind = 0
$prefName = "未读（复判旧帧）"
$rect = New-Object CornerW32+RECT

if ([string]::IsNullOrEmpty($FullPng)) {
    if ([string]::IsNullOrEmpty($Exe)) {
        $repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
        $Exe = Join-Path $repo "build-693\stage-record\bin\Palune.exe"
    }
    if (-not (Test-Path -LiteralPath $Exe)) { throw "找不到 Palune.exe：$Exe" }
    if (-not (Test-Path -LiteralPath $Media)) { throw "找不到样本视频：$Media" }
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

    $cfg = Join-Path $OutDir "cfg"
    New-Item -ItemType Directory -Force -Path $cfg | Out-Null
    Set-Content -LiteralPath (Join-Path $cfg "settings.toml") `
        -Value "[ui]`ntheme = `"$Theme`"`npanelDock = `"float`"`nmotionTier = `"off`"`n" -Encoding utf8NoBOM
    $env:PALUNE_CONFIG_DIR = $cfg

    Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 6
    # 直接让应用按目标尺寸起来：启动后再 SetWindowPos 会被 --ui-size 的后续应用盖回去
    # （首版就栽在这里：设了 2000×1400，三秒后读回来还是 3200×1800，于是按错位的角落裁）。
    Start-Process -FilePath $Exe -ArgumentList @("--open", $Media, "--ui-theme", $Theme,
        "--ui-size", "$($WinW)x$($WinH)") | Out-Null
    for ($i = 0; $i -lt 40; $i++) {
        Start-Sleep -Seconds 2
        $proc = Get-Process Palune -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($proc -and $proc.MainWindowHandle -ne 0) { $hwnd = $proc.MainWindowHandle; $palunePid = $proc.Id; break }
    }
    if ($hwnd -eq [IntPtr]::Zero) { throw "Palune 主窗没起来" }

    for ($i = 0; $i -lt 3; $i++) {
        [void][CornerW32]::SetWindowPos($hwnd, [IntPtr]::Zero, $WinX, $WinY, $WinW, $WinH, 0x0004)
        Start-Sleep -Seconds 3
        [void][CornerW32]::GetWindowRect($hwnd, [ref]$rect)
        if (($rect.R - $rect.L) -eq $WinW -and ($rect.B - $rect.T) -eq $WinH) { break }
    }
    if (($rect.R - $rect.L) -ne $WinW -or ($rect.B - $rect.T) -ne $WinH) {
        throw "窗口没能摆到 ${WinW}×${WinH}，当前 $($rect.R - $rect.L)×$($rect.B - $rect.T)：裁角坐标不可信，先修脚本再判"
    }

    # 形状来源：有没有装 Region（DWM 接管时为 0）
    $rgn = [CornerW32]::CreateRectRgn(0, 0, 0, 0)
    $regionKind = [CornerW32]::GetWindowRgn($hwnd, $rgn)
    [void][CornerW32]::DeleteObject($rgn)
    $pref = 0
    [void][CornerW32]::DwmGetWindowAttribute($hwnd, 33, [ref]$pref, 4)
    $prefName = switch ($pref) { 1 { "DONOTROUND" } 2 { "ROUND 8" } 3 { "ROUNDSMALL 4" } default { "其他($pref)" } }
    if ($pref -eq 3) { $RadiusLogical = 4 } elseif ($pref -eq 2) { $RadiusLogical = 8 }

    $dpi = [CornerW32]::GetDpiForWindow($hwnd)
    if ($dpi -gt 0) { $Dpi = [int]$dpi }

    # 角部像素只能从桌面抓，所以应用必须压在别的窗口上面：否则抓到的可能是盖在上面的
    # 别的窗口，裁出来是一片纯色（实测栽过一次：统计机前台的画图窗口把角盖住，角部只剩 2 色）。
    # SetForegroundWindow 在别人持有前台时会失败（Windows 前台锁），所以直接抬成 TOPMOST，
    # 再用 WindowFromPoint 自证这个位置确实是本应用的窗，抓完退掉 TOPMOST。
    [void][CornerW32]::ShowWindow($hwnd, 9)   # SW_RESTORE
    [void][CornerW32]::SetWindowPos($hwnd, [IntPtr](-1), $WinX, $WinY, $WinW, $WinH, 0x0004 -bor 0x0040)
    Start-Sleep -Milliseconds 900
    $pt = New-Object CornerW32+POINT
    $pt.X = [int](($rect.L + $rect.R) / 2)
    $pt.Y = [int](($rect.T + $rect.B) / 2)
    $topHwnd = [CornerW32]::WindowFromPoint($pt)
    $topPid = 0
    [void][CornerW32]::GetWindowThreadProcessId($topHwnd, [ref]$topPid)
    if ($topPid -ne $palunePid) {
        [void][CornerW32]::SetWindowPos($hwnd, [IntPtr](-2), $WinX, $WinY, $WinW, $WinH, 0x0004)
        Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
        throw "窗口中心点上压着的是别的进程的窗口（pid=$topPid，应用 pid=$palunePid）：抓到的角不是应用画面，本轮不判"
    }
    Start-Sleep -Milliseconds 700

    $sw = [CornerW32]::GetSystemMetrics(0)
    $sh = [CornerW32]::GetSystemMetrics(1)
    $full = New-Object System.Drawing.Bitmap($sw, $sh)
    $g = [System.Drawing.Graphics]::FromImage($full)
    $g.CopyFromScreen(0, 0, 0, 0, $full.Size)
    $g.Dispose()
    $shotPath = Join-Path $OutDir "corner-$Theme-full.png"
    $full.Save($shotPath, [System.Drawing.Imaging.ImageFormat]::Png)
}
else {
    if (-not (Test-Path -LiteralPath $FullPng)) { throw "找不到全屏图：$FullPng" }
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    $full = [System.Drawing.Bitmap]::FromFile($FullPng)
    $sw = $full.Width
    $sh = $full.Height
    $shotPath = $FullPng
    $rect.L = $WinX; $rect.T = $WinY; $rect.R = $WinX + $WinW; $rect.B = $WinY + $WinH
}

# 锁屏时 CopyFromScreen 只回黑帧（LogonUI 在前台，桌面合成不落地）。这时逐行扫描会得出
# "一行中间色都没有"，看着像"Region 又回来了"——先自证这一帧不是黑的，否则整个判据都是假红。
$probe = @{}
for ($y = 0; $y -lt $sh; $y += 60) {
    for ($x = 0; $x -lt $sw; $x += 60) {
        $c = $full.GetPixel($x, $y)
        $probe["$($c.R),$($c.G),$($c.B)"] = 1
    }
}
if ($probe.Count -lt 24) {
    $full.Dispose()
    if ($hwnd -ne [IntPtr]::Zero) { Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force }
    throw "抓屏只有 $($probe.Count) 种颜色，是黑帧（会话已被锁）：本轮不判，解锁后重跑"
}

$x0 = $rect.R - 36
$y0 = $rect.T - 4
$crop = New-Object System.Drawing.Bitmap($n, $n)
$g2 = [System.Drawing.Graphics]::FromImage($crop)
$g2.DrawImage($full, (New-Object System.Drawing.Rectangle(0, 0, $n, $n)),
    (New-Object System.Drawing.Rectangle($x0, $y0, $n, $n)), [System.Drawing.GraphicsUnit]::Pixel)
$g2.Dispose()
$tag = if ([string]::IsNullOrEmpty($FullPng)) { $Theme } else { "rejudge" }
$cropPng = Join-Path $OutDir "corner-$tag-crop.png"
$crop.Save($cropPng, [System.Drawing.Imaging.ImageFormat]::Png)

$radiusPx = [int][Math]::Round($RadiusLogical * $Dpi / 96.0)
$m = Measure-CornerArc -Bitmap $crop -RadiusPx $radiusPx -N $n

$crop.Dispose()
$full.Dispose()
if ($hwnd -ne [IntPtr]::Zero) { Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force }

# 判定只落在"弧是谁画的"这件因果上：装了 Region 就一定是二值掩码（必有台阶）；
# DWM 偏好是 ROUND/ROUNDSMALL 就由合成器带抗锯齿画弧。像素读数只当旁证打出来——
# 它随窗面内容与背后桌面变（同一台机实测 96～227 色），当判据会误判。
$shapeKnown = ($prefName -like "ROUND*") -or ($prefName -like "ROUNDSMALL*")
$verdict = if ($regionKind -ne 0) { "FAIL 装了 Region（二值掩码，必有台阶）" }
           elseif ($hwnd -ne [IntPtr]::Zero -and -not $shapeKnown) { "FAIL 没有圆角档（DWM 偏好=$prefName）" }
           elseif ($hwnd -eq [IntPtr]::Zero) { "旧帧复判：形状来源未知，只看读数与角部图" }
           else { "PASS 弧由 DWM 合成器画（$prefName，带抗锯齿）" }

"主题=$tag  窗口 rect=($($rect.L),$($rect.T))-($($rect.R),$($rect.B))  屏幕 ${sw}x${sh}  DPI=$Dpi  角半径=${RadiusLogical}逻辑/${radiusPx}物理px"
"形状来源：hasRegion=$($regionKind -ne 0)  DWM偏好=$prefName"
"右上角 ${n}x${n}（旁证，不构成判定）：角弧 $($m.ArcRows) 行，其中 $($m.ArcSoft) 行边缘出现中间色 = $('{0:P0}' -f $m.ArcSoftRatio)，共 $($m.ArcMid) 个中间色"
"旁证（角弧以下直边，不参与判定）：$($m.CtlRows) 行共 $($m.CtlMid) 个中间色 = 每行 $('{0:N2}' -f $m.CtlPerRow)（直边也会数出中间色，因为窗面里本身可能有渐变）"
"颜色数=$($m.Distinct)（仅记录；它随窗面内容变，不作判据）"
"原图：$shotPath"
"角部：$cropPng"
"判定：$verdict"
if ($verdict -like "FAIL*") { exit 1 }
