$ErrorActionPreference = "Stop"
$root = "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$exe = Join-Path $root "build\Release\Palune.exe"
$sample = "C:\palune-shot\media\probe.mp4"

function Run-Case([string]$label, [string]$cfg, [string]$extra) {
    $env:PALUNE_CONFIG_DIR = $cfg
    $log = Join-Path $cfg "logs\palune.log"
    if (Test-Path $log) { [IO.File]::Delete($log) }
    Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 600
    $args = @("--open", $sample, "--ui-size", "1440x900")
    if ($extra -ne "") { $args += $extra.Split(" ") }
    Start-Process -FilePath $exe -ArgumentList $args | Out-Null
    Start-Sleep -Seconds 9
    "--- $label"
    if (Test-Path $log) {
        Get-Content $log | Select-String -Pattern "视频内缩|布局 .* 已构建|面板首次打开" | ForEach-Object { "    " + $_.Line }
    } else { "    (无日志)" }
    Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 400
}

Run-Case "A · 队列关闭（基线）" "C:\palune-shot\cfg-g0" ""
Run-Case "A · 队列打开（openQueue）" "C:\palune-shot\cfg-g2" "--ui-actions openQueue"
Run-Case "A · 队列开→关" "C:\palune-shot\cfg-g3" "--ui-actions openQueue,openQueue"
Run-Case "B · 队列打开（检查器）" "C:\palune-shot\cfg-g4" "--ui-theme B --ui-actions openQueue"