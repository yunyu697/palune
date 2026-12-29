# 窗口外框圆角的机侧判据（4.9.0-beta8 / T-84）。
#
# 为什么要有这个脚本：窗口弧由两种机制画——DWM（带抗锯齿）与 SetWindowRgn（二值掩码，
# 必带台阶）。`PALUNE_SHOT_RGN` 只能报"这一轮装没装 Region"，报不了"屏幕上那条弧滑不滑"，
# 而 Region 与 DWM 两条路都不改变 QML 场景，`--ui-capture` 也拍不到窗角（它只截客户区）。
# 所以角部只能靠**桌面像素**判：进程 DPI 感知 → 抓全屏 → 裁右上角 → 数颜色数与最大跳变。
#
# 判据（本机 3840×2160 / DPI 192 实测标定）：
#   抗锯齿弧：44×44 角部颜色数 ≥ 120（实测 227），相邻列没有硬跳
#   Region 弧：颜色数 ≤ 80（实测 46），边界一步到位（0 → 最亮）
# 阈值取在两者中间，改回 Region 立刻红。
#
# 用法：
#   pwsh -NoProfile -File tools/qa/capture_window_corner.ps1 -Theme A -OutDir D:\palune-qa\t84b
param(
    [string]$Exe = "",
    [ValidateSet("A", "B", "C")][string]$Theme = "A",
    [string]$Media = "D:\palune-qa\t28\media\e01.mp4",
    [string]$OutDir = "D:\palune-qa\t84b",
    [int]$WinW = 2000,
    [int]$WinH = 1400,
    [int]$MinDistinct = 120,
    [int]$MaxBinary = 80
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrEmpty($Exe)) {
    $repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    $Exe = Join-Path $repo "build-693\stage-record\bin\Palune.exe"
}
if (-not (Test-Path -LiteralPath $Exe)) { throw "找不到 Palune.exe：$Exe" }
if (-not (Test-Path -LiteralPath $Media)) { throw "找不到样本视频：$Media" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class CornerW32 {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  [DllImport("user32.dll")] public static extern int GetWindowRgn(IntPtr h, IntPtr rgn);
  [DllImport("gdi32.dll")] public static extern IntPtr CreateRectRgn(int a, int b, int c, int d);
  [DllImport("gdi32.dll")] public static extern bool DeleteObject(IntPtr o);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int attr, out int val, int size);
}
"@
# PER_MONITOR_AWARE_V2：不感知 DPI 的进程 GetWindowRect 与 CopyFromScreen 会落在两套坐标里，
# 裁出来是一片壁纸色，看着像"窗口不在那儿"（T-84 头两版探针栽在这里）。
[void][CornerW32]::SetProcessDpiAwarenessContext([IntPtr](-4))

function Wait-MainWindow {
    for ($i = 0; $i -lt 40; $i++) {
        Start-Sleep -Seconds 2
        $proc = Get-Process Palune -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($proc -and $proc.MainWindowHandle -ne 0) { return $proc.MainWindowHandle }
    }
    return [IntPtr]::Zero
}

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
$hwnd = Wait-MainWindow
if ($hwnd -eq [IntPtr]::Zero) { throw "Palune 主窗没起来" }

$rect = New-Object CornerW32+RECT
for ($i = 0; $i -lt 3; $i++) {
    [void][CornerW32]::SetWindowPos($hwnd, [IntPtr]::Zero, 400, 240, $WinW, $WinH, 0x0004)
    Start-Sleep -Seconds 3
    [void][CornerW32]::GetWindowRect($hwnd, [ref]$rect)
    if (($rect.R - $rect.L) -eq $WinW -and ($rect.B - $rect.T) -eq $WinH) { break }
}
if (($rect.R - $rect.L) -ne $WinW -or ($rect.B - $rect.T) -ne $WinH) {
    throw "窗口没能摆到 ${WinW}×${WinH}，当前 $($rect.R - $rect.L)×$($rect.B - $rect.T)：裁角坐标不可信，先修脚本再判"
}
$sw = [CornerW32]::GetSystemMetrics(0)
$sh = [CornerW32]::GetSystemMetrics(1)

# 形状来源：有没有装 Region（DWM 接管时为 0）
$rgn = [CornerW32]::CreateRectRgn(0, 0, 0, 0)
$regionKind = [CornerW32]::GetWindowRgn($hwnd, $rgn)
[void][CornerW32]::DeleteObject($rgn)
$pref = 0
[void][CornerW32]::DwmGetWindowAttribute($hwnd, 33, [ref]$pref, 4)
$prefName = switch ($pref) { 1 { "DONOTROUND" } 2 { "ROUND 8" } 3 { "ROUNDSMALL 4" } default { "其他($pref)" } }

$full = New-Object System.Drawing.Bitmap($sw, $sh)
$g = [System.Drawing.Graphics]::FromImage($full)
$g.CopyFromScreen(0, 0, 0, 0, $full.Size)
$g.Dispose()
$fullPng = Join-Path $OutDir "corner-$Theme-full.png"
$full.Save($fullPng, [System.Drawing.Imaging.ImageFormat]::Png)

# 锁屏时 CopyFromScreen 只回黑帧（LogonUI 在前台，桌面合成不落地）。这时数颜色会得到 1，
# 看着像"Region 又回来了"——先自证这一帧不是黑的，否则整个判据都是假红。
$probe = @{}
for ($y = 0; $y -lt $sh; $y += 60) {
    for ($x = 0; $x -lt $sw; $x += 60) {
        $c = $full.GetPixel($x, $y)
        $probe["$($c.R),$($c.G),$($c.B)"] = 1
    }
}
if ($probe.Count -lt 24) {
    $full.Dispose()
    Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    throw "抓屏只有 $($probe.Count) 种颜色，是黑帧（会话已被锁）：本轮不判，解锁后重跑"
}

$n = 44
$x0 = $rect.R - 36
$y0 = $rect.T - 4
$crop = New-Object System.Drawing.Bitmap($n, $n)
$g2 = [System.Drawing.Graphics]::FromImage($crop)
$g2.DrawImage($full, (New-Object System.Drawing.Rectangle(0, 0, $n, $n)),
    (New-Object System.Drawing.Rectangle($x0, $y0, $n, $n)), [System.Drawing.GraphicsUnit]::Pixel)
$g2.Dispose()
$cropPng = Join-Path $OutDir "corner-$Theme-crop.png"
$crop.Save($cropPng, [System.Drawing.Imaging.ImageFormat]::Png)

$seen = @{}
for ($y = 0; $y -lt $n; $y++) {
    for ($x = 0; $x -lt $n; $x++) {
        $c = $crop.GetPixel($x, $y)
        $seen["$($c.R),$($c.G),$($c.B)"] = 1
    }
}
$distinct = $seen.Count

# 边缘逐行亮度：找出每行"从桌面过渡到窗面"的中间色个数——二值掩码几乎没有中间色。
$blend = 0
for ($y = 0; $y -lt $n; $y++) {
    $row = @()
    for ($x = 0; $x -lt $n; $x++) {
        $c = $crop.GetPixel($x, $y)
        $row += [int]($c.R * 0.299 + $c.G * 0.587 + $c.B * 0.114)
    }
    $lo = ($row | Measure-Object -Minimum).Minimum
    $hi = ($row | Measure-Object -Maximum).Maximum
    if ($hi - $lo -lt 12) { continue }
    foreach ($v in $row) { if ($v -gt $lo + 4 -and $v -lt $hi - 4) { $blend++ } }
}

$crop.Dispose()
$full.Dispose()
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force

$verdict = if ($distinct -ge $MinDistinct) { "PASS 抗锯齿" }
           elseif ($distinct -le $MaxBinary) { "FAIL 硬边（Region 又回来了）" }
           else { "WARN 介于两者之间，需看原图" }

"主题=$Theme  窗口 rect=($($rect.L),$($rect.T))-($($rect.R),$($rect.B))  屏幕 ${sw}x${sh}"
"形状来源：hasRegion=$($regionKind -ne 0)  DWM偏好=$prefName"
"右上角 ${n}x${n}：颜色数=$distinct（阈值 PASS≥$MinDistinct / FAIL≤$MaxBinary）  过渡像素=$blend"
"原图：$fullPng"
"角部：$cropPng"
"判定：$verdict"
if ($verdict -like "FAIL*") { exit 1 }
