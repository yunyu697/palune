<#
.SYNOPSIS
软件 OpenGL 兜底探针：验证「没有硬件 OpenGL 的机器也打得开」。

.DESCRIPTION
判据落在因果上，不数颜色：
  1. 安装树里必须有 opengl32sw.dll（没有它，Qt 在任何硬件 GL 不可用的机器上都会
     直接弹「Failed to initialize graphics backend for OpenGL」然后退出）；
  2. 两轮启动都必须由应用自己写出窗口帧（--ui-capture 的 PNG）：GL 后端起不来时
     应用根本走不到拍照那一步；
  3. 日志里不许出现 GL 初始化失败的三种原话。
颜色众数只作旁证打印，用来挡「窗口是白的但 PNG 存在」这种明显空帧，不参与判定。

.PARAMETER BinDir
安装树 bin 目录（默认 build-693\stage-record\bin，即打包链实际装出来的那一份）。

.PARAMETER OutDir
取证输出目录。

.PARAMETER Media
用来打开的媒体文件。

.PARAMETER TimeoutSec
单轮等待上限（本机冷启动实测 60~90 s，默认 200）。

.EXAMPLE
pwsh -NoProfile -File .\tools\qa\probe_software_gl.ps1
#>
[CmdletBinding()]
param(
    [string]$BinDir = 'build-693\stage-record\bin',
    [string]$OutDir = 'D:\palune-qa\t86',
    [string]$Media = 'D:\palune-qa\t28\media\e01.mp4',
    [int]$TimeoutSec = 200
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

# 进度行必须走 host 而不是 Write-Output：Invoke-Round 的返回值就是这一轮的读数对象，
# 一旦函数内部的进度行也进了输出流，外面拿到的 $rounds 里就会混进字符串，
# 判定循环读 $r.Tag / $r.GotWindowPng 全是空值——本轮就撞过这个（判定报「：没有写出窗口帧」）。
function Write-Step($msg) { Write-Host "[probe] $msg" }

function Get-DistinctColorCount($pngPath) {
    # 旁证用：把帧缩到 64x36 数颜色。整块纯色（白/黑）说明窗口没真画出内容。
    $bmp = [System.Drawing.Bitmap]::FromFile($pngPath)
    try {
        $small = New-Object System.Drawing.Bitmap 64, 36
        $g = [System.Drawing.Graphics]::FromImage($small)
        $g.DrawImage($bmp, 0, 0, 64, 36)
        $g.Dispose()
        $set = New-Object 'System.Collections.Generic.HashSet[int]'
        for ($y = 0; $y -lt 36; $y++) {
            for ($x = 0; $x -lt 64; $x++) {
                [void]$set.Add($small.GetPixel($x, $y).ToArgb())
            }
        }
        $small.Dispose()
        return $set.Count
    } finally {
        $bmp.Dispose()
    }
}

function Invoke-Round {
    param(
        [string]$Tag,
        [string]$Exe,
        [string]$ConfigDir,
        [hashtable]$EnvOverride
    )

    $uiPng = Join-Path $OutDir "$Tag-ui.png"
    $screenPng = Join-Path $OutDir "$Tag-screen.png"
    foreach ($f in @($uiPng, $screenPng)) {
        if (Test-Path -LiteralPath $f) { [IO.File]::Delete($f) }
    }
    if (Test-Path -LiteralPath $ConfigDir) { [IO.Directory]::Delete($ConfigDir, $true) }

    # 环境变量先清干净，再按本轮需要注入：残留的 QT_OPENGL 会让「自动兜底」这一轮
    # 变成「强制软件 GL」，两轮就测成了同一件事。
    foreach ($k in @('QT_OPENGL', 'QT_QUICK_BACKEND', 'QT_OPENGL_DLL')) {
        Remove-Item -LiteralPath "Env:\$k" -ErrorAction SilentlyContinue
    }
    $env:PALUNE_CONFIG_DIR = $ConfigDir
    $env:PALUNE_SHOT_DELAY = '3500'
    $env:PALUNE_SHOT_SCREEN_DELAY = '1500'
    foreach ($k in $EnvOverride.Keys) { Set-Item -LiteralPath "Env:\$k" -Value $EnvOverride[$k] }

    $startArgs = @('--open', $Media, '--ui-theme', 'A', '--ui-size', '1600x900',
                   '--ui-capture', $uiPng, '--ui-screen-capture', $screenPng)
    $proc = Start-Process -FilePath $Exe -ArgumentList $startArgs -PassThru
    Write-Step ("{0}：启动 pid={1}" -f $Tag, $proc.Id)

    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $gotUi = $false
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if (Test-Path -LiteralPath $uiPng) {
            # 文件出现后还要等它写完
            Start-Sleep -Milliseconds 800
            $gotUi = $true
            break
        }
        if ($proc.HasExited) { break }
    }

    $logPath = Join-Path $ConfigDir 'logs\palune.log'
    $logText = if (Test-Path -LiteralPath $logPath) { Get-Content -LiteralPath $logPath -Raw } else { '' }

    $exited = $proc.HasExited
    $exitCode = if ($exited) { $proc.ExitCode } else { $null }
    if (-not $exited) {
        # 应用拍完照不一定自退；本探针只关心「拍到了没有」，收尾一律结束进程。
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 1200
        # 单实例保护：不等它真退干净，下一轮会被上一轮挡掉。
        for ($i = 0; $i -lt 20; $i++) {
            if (-not (Get-Process -Id $proc.Id -ErrorAction SilentlyContinue)) { break }
            Start-Sleep -Milliseconds 500
        }
    }

    $size = if ($gotUi -and (Test-Path -LiteralPath $uiPng)) { (Get-Item -LiteralPath $uiPng).Length } else { 0 }
    $colors = if ($size -gt 0) { Get-DistinctColorCount $uiPng } else { 0 }
    $glFail = @('Failed to initialize graphics backend',
                'Failed to load opengl32sw',
                'Failed to create RHI') |
              Where-Object { $logText.Contains($_) }
    $backendLine = ($logText -split "`n" | Where-Object { $_ -match 'mpv 渲染上下文已创建' } |
                    Select-Object -Last 1)
    if ($backendLine) { $backendLine = $backendLine.Trim() }

    [ordered]@{
        Tag           = $Tag
        Env           = ($EnvOverride.Keys | ForEach-Object { "$_=$($EnvOverride[$_])" }) -join ' '
        Pid           = $proc.Id
        Exited        = $exited
        ExitCode      = $exitCode
        GotWindowPng  = $gotUi
        PngBytes      = $size
        DistinctColors = $colors
        BackendLine   = $backendLine
        GlFailLines   = ($glFail -join ' | ')
    }
}

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not [IO.Path]::IsPathRooted($BinDir)) { $BinDir = Join-Path $repo $BinDir }
$exe = Join-Path $BinDir 'Palune.exe'
$swGl = Join-Path $BinDir 'opengl32sw.dll'
[IO.Directory]::CreateDirectory($OutDir) | Out-Null

Write-Step ("安装树：{0}" -f $BinDir)
if (-not (Test-Path -LiteralPath $exe)) { throw "找不到 Palune.exe：$exe" }

# 单实例保护：上一轮留下的 Palune 会把这一轮的启动直接挡掉，测出来的「没出画面」
# 就是假的。开测前先清干净（探针只用 --ui-* 参数驱动，不会碰用户正在播的会话）。
Get-Process Palune -ErrorAction SilentlyContinue | ForEach-Object {
    Write-Step ("结束残留进程 pid={0}" -f $_.Id)
    Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 1500

# 判据 1：DLL 在位
$dllOk = Test-Path -LiteralPath $swGl
$dllBytes = if ($dllOk) { (Get-Item -LiteralPath $swGl).Length } else { 0 }
Write-Step ("opengl32sw.dll 在位={0} 字节={1:N0}" -f $dllOk, $dllBytes)

$rounds = @()
if ($dllOk) {
    $rounds += (Invoke-Round -Tag 'swgl-forced' -Exe $exe `
                    -ConfigDir (Join-Path $env:LOCALAPPDATA 'PaluneQA\swgl-forced') `
                    -EnvOverride @{ 'QT_OPENGL' = 'software' })
    $rounds += (Invoke-Round -Tag 'swgl-auto' -Exe $exe `
                    -ConfigDir (Join-Path $env:LOCALAPPDATA 'PaluneQA\swgl-auto') `
                    -EnvOverride @{})
} else {
    # DLL 不在位仍是有效的一轮：它应当红，红才说明这条判据真在管这件事。
    $rounds += (Invoke-Round -Tag 'swgl-missing' -Exe $exe `
                    -ConfigDir (Join-Path $env:LOCALAPPDATA 'PaluneQA\swgl-missing') `
                    -EnvOverride @{})
}

$report = Join-Path $OutDir 'software-gl-probe.json'
@{ binaryDir = $BinDir; dllPresent = $dllOk; dllBytes = $dllBytes; rounds = $rounds } |
    ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $report -Encoding utf8

Write-Output ''
Write-Output '=== 读数 ==='
$rounds | ForEach-Object {
    Write-Output ("{0,-14} 窗口帧={1,-5} {2,10:N0} B  颜色数={3,4}  退出={4}  后端：{5}" -f
        $_.Tag, $_.GotWindowPng, $_.PngBytes, $_.DistinctColors, $_.Exited, $_.BackendLine)
    if ($_.GlFailLines) { Write-Output ("                GL 失败原话：{0}" -f $_.GlFailLines) }
}

Write-Output ''
Write-Output '=== 判定 ==='
$fails = @()
if (-not $dllOk) { $fails += '安装树缺 opengl32sw.dll' }
foreach ($r in $rounds) {
    if ($r.GlFailLines) { $fails += ("{0}：日志出现 GL 初始化失败" -f $r.Tag) }
    if (-not $r.GotWindowPng) { $fails += ("{0}：没有写出窗口帧" -f $r.Tag) }
    if ($r.GotWindowPng -and $r.DistinctColors -lt 8) { $fails += ("{0}：窗口帧只有 {1} 种颜色（空帧）" -f $r.Tag, $r.DistinctColors) }
}
if ($fails.Count -gt 0) {
    $fails | ForEach-Object { Write-Output ("FAIL  {0}" -f $_) }
    Write-Output ("报告：{0}" -f $report)
    exit 1
}
Write-Output ("PASS  无硬件 OpenGL 时两种启动方式都能出画面（{0} 轮全绿）" -f $rounds.Count)
Write-Output ("报告：{0}" -f $report)
exit 0

