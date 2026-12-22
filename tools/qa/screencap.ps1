<#
screencap.ps1 — 窗口级截图（用于取证 mpv 原生子窗所在的主窗，以及独立设置窗）

为什么不用 --ui-capture：那个走 QWindow::grabWindow()，行为与窗口表面绑定；
本机桌面级 CopyFromScreen 只拿到壁纸层（DWM 合成结果不可读），所以统一走 PrintWindow。

已知边界：mpv 用 wid 嵌入的是原生子窗，PrintWindow 抓不到其像素（画面区为底色），
所以「压白画面」的最坏情况用判据 D17 数值证明，不用截图。

用法：
  pwsh -File tools/qa/screencap.ps1 -Out D:\x.png
  pwsh -File tools/qa/screencap.ps1 -Out D:\x.png -TitleLike '设置' -Wait 6000 -Scale 0.5
#>
param(
  [string]$Out = "",
  [string]$Proc = "Palune",
  [string]$TitleLike = "",
  [int]$Wait = 4000,
  [double]$Scale = 1.0
)

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class WShot {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
}
"@
[WShot]::SetProcessDPIAware() | Out-Null

Start-Sleep -Milliseconds $Wait

$cands = Get-Process -Name $Proc -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 }
if ($TitleLike -ne "") { $cands = $cands | Where-Object { $_.MainWindowTitle -like "*$TitleLike*" } }
$p = $cands | Select-Object -First 1
if (-not $p) { Write-Output "FAIL no window for $Proc like '$TitleLike'"; exit 2 }
$h = $p.MainWindowHandle
if ([WShot]::IsIconic($h)) { [WShot]::ShowWindow($h, 9) | Out-Null; Start-Sleep -Milliseconds 900 }
[WShot]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 700

$r = New-Object WShot+RECT
[WShot]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.Right - $r.Left; $hh = $r.Bottom - $r.Top
if ($w -le 0 -or $hh -le 0) { Write-Output "FAIL empty rect"; exit 3 }

$bmp = New-Object System.Drawing.Bitmap($w, $hh)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
$ok = [WShot]::PrintWindow($h, $hdc, [uint32]2)
$g.ReleaseHdc($hdc); $g.Dispose()
if (-not $ok) { Write-Output "FAIL PrintWindow"; exit 4 }

$img = $bmp
if ($Scale -gt 0 -and [Math]::Abs($Scale - 1.0) -gt 0.01) {
  $img = New-Object System.Drawing.Bitmap($bmp, [int]($w*$Scale), [int]($hh*$Scale))
  $bmp.Dispose()
}
if (Test-Path $Out) { [IO.File]::Delete($Out) }
$img.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$img.Dispose()
Write-Output "OK $Out ${w}x${hh} $((Get-Item $Out).Length) B title='$($p.MainWindowTitle)'"