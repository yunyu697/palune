$ErrorActionPreference = "Stop"
$root = "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$exe = Join-Path $root "build\Release\Palune.exe"
$out = "C:\palune-shot"

# 两级目录 + 两组片源：用来验证"按文件夹分组"是真的分组，而不是一行行平铺。
$season = Join-Path $out "media\Season 01"
New-Item -ItemType Directory -Path $season -Force | Out-Null
$samples = Join-Path $root "qa\runtime\samples"
Copy-Item (Join-Path $samples "01-h264-1080p-aac.mp4") (Join-Path $season "E01.mkv") -Force
Copy-Item (Join-Path $samples "03-h264-480p-aac.mp4") (Join-Path $season "E02.mkv") -Force
$watchEmpty = Join-Path $out "watch-empty"
New-Item -ItemType Directory -Path $watchEmpty -Force | Out-Null

function Write-Cfg([string]$dir, [bool]$pinned) {
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $items = @(
        (Join-Path $season "E02.mkv"),
        (Join-Path $season "E01.mkv"),
        (Join-Path $samples "01-h264-1080p-aac.mp4"),
        (Join-Path $samples "03-h264-480p-aac.mp4"),
        (Join-Path $samples "05-h264-720p-aac.mp4")
    ) | ForEach-Object { '    {"path": "' + ($_ -replace '\\','\\') + '"}' }
    $json = "{`n  `"version`": 1,`n  `"current`": 0,`n  `"items`": [`n" + ($items -join ",`n") + "`n  ]`n}`n"
    [IO.File]::WriteAllText((Join-Path $dir "queue.json"), $json, (New-Object System.Text.UTF8Encoding($false)))
    $pin = if ($pinned) { "true" } else { "false" }
    $watch = (($watchEmpty -replace '\\','\\'))
    $toml = @"
# Palune 配置文件（M1 起格式冻结，未知键会保留）
[ui]
theme = "A"

[queue]
pinned = $pin
watchEnabled = true
watchFolders = ["$watch"]
"@
    [IO.File]::WriteAllText((Join-Path $dir "settings.toml"), $toml, (New-Object System.Text.UTF8Encoding($false)))
}

function Shoot([string]$cfg, [string]$theme, [string]$size, [string]$name, [string]$panel, [string]$extraKey, [string]$extraValue) {
    $png = Join-Path $out $name
    if (Test-Path $png) { [IO.File]::Delete($png) }
    Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
    $env:PALUNE_CONFIG_DIR = $cfg
    if ($extraKey) { Set-Item -Path ("Env:" + $extraKey) -Value $extraValue }
    $args = @("--ui-panel", $panel, "--ui-theme", $theme, "--ui-capture", $png, "--ui-size", $size)
    $p = Start-Process -FilePath $exe -ArgumentList $args -PassThru
    try { $p | Wait-Process -Timeout 90 } catch { }
    Start-Sleep -Milliseconds 300
    if ($extraKey) { Remove-Item -Path ("Env:" + $extraKey) }
    if (Test-Path $png) { "OK   $name  $((Get-Item $png).Length) B" } else { "MISS $name" }
}

$cfgA = Join-Path $out "cfg-f1"
$cfgPin = Join-Path $out "cfg-f2"
Write-Cfg $cfgA $false
Write-Cfg $cfgPin $true

Shoot $cfgA "A" "1440x900" "f-A-1440.png" "queue" $null $null
Shoot $cfgA "A" "1000x640" "f-A-1000.png" "queue" $null $null
Shoot $cfgA "C" "1440x900" "f-C-1440.png" "queue" $null $null
Shoot $cfgPin "A" "1440x900" "f-A-1440-pinned.png" "queue" $null $null
Shoot $cfgA "A" "1440x900" "f-settings-play.png" "settings" "PALUNE_SETTINGS_PAGE" "1"
Shoot $cfgA "C" "1280x800" "f-settings-play-c.png" "settings" "PALUNE_SETTINGS_PAGE" "1"
Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
# 播放页尾部：滚动后截一张，验证「播放队列」区块与滚动条都没有压住内容。
$png = Join-Path $out "f-settings-playscroll.png"
if (Test-Path $png) { [IO.File]::Delete($png) }
Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 400
$env:PALUNE_CONFIG_DIR = $cfgA
$env:PALUNE_SETTINGS_PAGE = "1"
$env:PALUNE_SHOT_SETTINGS_SCROLL_AFTER = "700"
$p2 = Start-Process -FilePath $exe -ArgumentList @("--ui-panel", "settings", "--ui-theme", "A", "--ui-capture", $png, "--ui-size", "1440x900") -PassThru
try { $p2 | Wait-Process -Timeout 90 } catch { }
Remove-Item Env:PALUNE_SETTINGS_PAGE
Remove-Item Env:PALUNE_SHOT_SETTINGS_SCROLL_AFTER
if (Test-Path $png) { "OK   f-settings-playscroll.png  $((Get-Item $png).Length) B" } else { "MISS f-settings-playscroll.png" }
Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force