$ErrorActionPreference = "Stop"
$root = "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$exe = Join-Path $root "build\Release\Palune.exe"
$out = "C:\palune-shot"
$cfg = Join-Path $out "cfg-q"
if (-not (Test-Path $cfg)) { New-Item -ItemType Directory -Path $cfg | Out-Null }
$env:PALUNE_CONFIG_DIR = $cfg

$samples = @(
    (Join-Path $root "qa\runtime\samples\01-h264-1080p-aac.mp4"),
    (Join-Path $root "qa\runtime\samples\03-h264-480p-aac.mp4"),
    "D:\Media\Movies\Severance\S01E03 - In Perpetuity.mkv"
)
$items = ($samples | ForEach-Object { '    {"path": "' + ($_ -replace '\\','\\') + '"}' }) -join ",`n"
$json = "{`n  `"version`": 1,`n  `"current`": 0,`n  `"items`": [`n$items`n  ]`n}`n"
[IO.File]::WriteAllText((Join-Path $cfg "queue.json"), $json, (New-Object System.Text.UTF8Encoding($false)))

foreach ($c in @(@{ Theme = "A"; Size = "1440x900"; Name = "q2-A-1440.png" },
                 @{ Theme = "A"; Size = "1000x640"; Name = "q2-A-1000.png" },
                 @{ Theme = "C"; Size = "1440x900"; Name = "q2-C-1440.png" },
                 @{ Theme = "B"; Size = "1440x900"; Name = "q2-B-1440.png" })) {
    $png = Join-Path $out $c.Name
    if (Test-Path $png) { [IO.File]::Delete($png) }
    Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
    $args = @("--ui-panel", "queue", "--ui-theme", $c.Theme, "--ui-capture", $png, "--ui-size", $c.Size)
    $p = Start-Process -FilePath $exe -ArgumentList $args -PassThru
    try { $p | Wait-Process -Timeout 60 } catch { }
    Start-Sleep -Milliseconds 300
    if (Test-Path $png) { "OK   $($c.Name)  $((Get-Item $png).Length) B" } else { "MISS $($c.Name)" }
}
Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force