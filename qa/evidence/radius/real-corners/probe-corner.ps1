param(
  [Parameter(Mandatory=$true)][string]$Exe,
  [Parameter(Mandatory=$true)][string]$Label,
  [string]$Theme = 'A',
  [string]$Back = 'Magenta',
  [Parameter(Mandatory=$true)][string]$OutDir
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class CEV {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr hWnd, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hWnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern bool InvalidateRect(IntPtr hWnd, IntPtr r, bool erase);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr hwnd, int attr, out RECT value, int size);
  public static string Text(IntPtr h) { var s=new StringBuilder(256); GetWindowText(h,s,256); return s.ToString(); }
  public static IntPtr Find(uint target, string title) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h,l) => {
      uint pid; GetWindowThreadProcessId(h,out pid);
      if (pid==target && IsWindowVisible(h) && Text(h)==title) { found=h; return false; }
      return true;
    }, IntPtr.Zero);
    return found;
  }
}
"@
function Lum($c) { return [int](0.2126*$c.R + 0.7152*$c.G + 0.0722*$c.B) }
function Hex($c) { return ('{0:X2}{1:X2}{2:X2}' -f $c.R,$c.G,$c.B) }
function RGB($hex) { $c=[System.Drawing.ColorTranslator]::FromHtml("#$hex"); return @($c.R,$c.G,$c.B) }

New-Item -ItemType Directory -Force $OutDir | Out-Null
$cfg = Join-Path $OutDir "config-$Label"
New-Item -ItemType Directory -Force $cfg | Out-Null
Set-Content -Path (Join-Path $cfg 'settings.toml') -Value "[ui]`ntheme = `"$Theme`"`n`n[window]`nx = 40`ny = 40`nwidth = 600`nheight = 400`nmaximized = false`n" -Encoding utf8

$form = New-Object System.Windows.Forms.Form
$form.FormBorderStyle='None'; $form.StartPosition='Manual'
$form.Bounds=New-Object System.Drawing.Rectangle(0,0,960,540)
$form.BackColor=[System.Drawing.Color]::FromName($Back)
$form.ShowInTaskbar=$false
$form.Show()

$env:PALUNE_CONFIG_DIR=$cfg
$p = Start-Process -FilePath $Exe -PassThru
try {
  for ($i=0;$i -lt 60;$i++){[System.Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 100}
  $video = [CEV]::Find([uint32]$p.Id,'Palune Video Surface - Palune')
  $main = [CEV]::Find([uint32]$p.Id,'Palune')
  if ($main -eq [IntPtr]::Zero -or $video -eq [IntPtr]::Zero) { throw "window not found main=$main video=$video" }
  [CEV]::SetWindowPos($form.Handle,$video,0,0,1920,1080,0x0010)|Out-Null
  [CEV]::InvalidateRect($form.Handle,[IntPtr]::Zero,$true)|Out-Null
  for ($i=0;$i -lt 10;$i++){[System.Windows.Forms.Application]::DoEvents();Start-Sleep -Milliseconds 100}

  $f = New-Object CEV+RECT; [CEV]::DwmGetWindowAttribute($main,9,[ref]$f,16)|Out-Null
  $W=$f.Right-$f.Left; $H=$f.Bottom-$f.Top
  $bmp = New-Object System.Drawing.Bitmap($W,$H)
  $gfx=[System.Drawing.Graphics]::FromImage($bmp)
  $gfx.CopyFromScreen($f.Left,$f.Top,0,0,(New-Object System.Drawing.Size($W,$H)),[System.Drawing.CopyPixelOperation]::SourceCopy)
  $gfx.Dispose()
  $bmp.Save((Join-Path $OutDir "$Label-window.png"),[System.Drawing.Imaging.ImageFormat]::Png)
  $bg = $bmp.GetPixel(0,0)
  $corners = @(
    @{n='TL'; x=0; y=0; dx=1; dy=1},
    @{n='TR'; x=$W-1; y=0; dx=-1; dy=1},
    @{n='BL'; x=0; y=$H-1; dx=1; dy=-1},
    @{n='BR'; x=$W-1; y=$H-1; dx=-1; dy=-1}
  )
  $result = [ordered]@{
    label=$Label; exe=$Exe; theme=$Theme; backdrop=$Back
    windowPx="${W}x${H}"; dpr=2
    backgroundHex=(Hex $bg)
    corners=[ordered]@{}
  }
  foreach ($c in $corners) {
    $diag=@()
    for ($i=0;$i -lt 16;$i++){ $diag += (Hex $bmp.GetPixel($c.x+$c.dx*$i,$c.y+$c.dy*$i)) }
    $lums = @($diag | ForEach-Object {
      $rgb = RGB $_
      [int](0.2126*$rgb[0] + 0.7152*$rgb[1] + 0.0722*$rgb[2])
    })
    $firstDark = -1
    for ($i=0;$i -lt $lums.Count;$i++){ if ($lums[$i] -le 25) { $firstDark=$i; break } }
    # 以对角线内侧（第 15 像素）作为窗口内容色参照。修好后的角：边框内侧
    # 应该立刻进入内容色；若还夹着桌面色（透明缝），与内容色的距离会明显偏大。
    $ref = RGB $diag[15]
    $gap=$false; $gapAt=-1
    if ($firstDark -ge 0) {
      for ($i=$firstDark+1; $i -lt [Math]::Min($firstDark+4,$lums.Count); $i++) {
        $cur = RGB $diag[$i]
        $diff = [Math]::Abs($cur[0]-$ref[0]) + [Math]::Abs($cur[1]-$ref[1]) + [Math]::Abs($cur[2]-$ref[2])
        if ($diff -gt 24) { $gap=$true; $gapAt=$i; break }
      }
    }
    $result.corners[$c.n] = [ordered]@{
      diagonal=$diag; luminance=$lums; firstDark=$firstDark; gap=$gap; gapAt=$gapAt
    }
    # 8x crop, 30x30 from the corner
    $cropX = if ($c.dx -gt 0) { 0 } else { $W-30 }
    $cropY = if ($c.dy -gt 0) { 0 } else { $H-30 }
    $crop = New-Object System.Drawing.Bitmap(30,30)
    for ($yy=0;$yy -lt 30;$yy++){ for($xx=0;$xx -lt 30;$xx++){ $crop.SetPixel($xx,$yy,$bmp.GetPixel($cropX+$xx,$cropY+$yy)) } }
    $big = New-Object System.Drawing.Bitmap(240,240)
    $gg=[System.Drawing.Graphics]::FromImage($big)
    $gg.InterpolationMode=[System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $gg.PixelOffsetMode=[System.Drawing.Drawing2D.PixelOffsetMode]::Half
    $gg.DrawImage($crop,0,0,240,240)
    $gg.Dispose()
    $big.Save((Join-Path $OutDir "$Label-$($c.n)-8x.png"),[System.Drawing.Imaging.ImageFormat]::Png)
    $big.Dispose(); $crop.Dispose()
  }
  $bmp.Dispose()
  ($result | ConvertTo-Json -Depth 6) | Set-Content -Path (Join-Path $OutDir "$Label.json") -Encoding utf8
  "OK $Label gap=$($result.corners['TL'].gap) bg=$(Hex $bg) size=${W}x${H}"
} finally {
  Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
  $form.Close(); $form.Dispose()
}
