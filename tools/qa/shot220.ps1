param(
  [string]$Out,
  [string]$Appearance = "dark",
  [string]$Accent = "",
  [string]$ChromeStyle = "tinted",
  [string]$ChromeOpacity = "0.92",
  [string]$Panel = "settings",
  [string]$Size = "1020x900",
  [int]$ScrollAfter = 275,
  [string]$OpenFile = "",
  [string]$UiActions = ""
)

$ErrorActionPreference = "Stop"
$repo = "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$shotDir = "D:\palune-shots220"
if (!(Test-Path $shotDir)) { New-Item -ItemType Directory -Path $shotDir | Out-Null }
$cfg = Join-Path $shotDir ("cfg-" + [IO.Path]::GetFileNameWithoutExtension($Out))
if (Test-Path $cfg) { [IO.Directory]::Delete($cfg, $true) }
New-Item -ItemType Directory -Path $cfg -Force | Out-Null
$toml = @"
[ui]
appearance = "$Appearance"
accentSeed = "$Accent"
chromeStyle = "$ChromeStyle"
chromeOpacity = $ChromeOpacity
language = "zh_CN"
[diag]
logLevel = "warn"
"@
[IO.File]::WriteAllText((Join-Path $cfg "settings.toml"), $toml)

Get-Process Palune -ErrorAction SilentlyContinue | ForEach-Object { $_.Kill() }
Start-Sleep -Milliseconds 500
if (Test-Path $Out) { [IO.File]::Delete($Out) }

$env:PALUNE_CONFIG_DIR = $cfg
$env:PALUNE_SETTINGS_PAGE = "0"
$env:PALUNE_SHOT_DELAY = "4000"
$env:PALUNE_SHOT_SETTINGS_SCROLL_AFTER = "$ScrollAfter"
$args = @("--ui-panel", $Panel, "--ui-capture", $Out, "--ui-size", $Size)
if ($OpenFile -ne "") { $args += @("--open", $OpenFile) }
if ($UiActions -ne "") { $args += @("--ui-actions", $UiActions) }
$p = Start-Process -FilePath (Join-Path $repo "build-693\Release\Palune.exe") -ArgumentList $args -PassThru
$p.WaitForExit(120000) | Out-Null
for ($i = 0; $i -lt 40; $i++) {
  Start-Sleep -Milliseconds 500
  if ((Test-Path $Out) -and (Get-Item $Out).Length -gt 10000) { break }
}
if (Test-Path $Out) { "OK $Out $((Get-Item $Out).Length) B exit=$($p.ExitCode)" } else { "MISSING $Out exit=$($p.ExitCode)" }