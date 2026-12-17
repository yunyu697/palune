# 媒体库门控 · 进程级取证（MAINPATH-1.0 §2.5 第 2/3 条）
#
# 做法：每次运行独立配置目录 + 一个假 Jellyfin 服务端 + 一条预置的系统凭据，
# 让「开库」这一组一定会去连服务器——这样「关库 0 请求」才是证据，而不是探针瞎了。
#   off     -> library.enabled=false，期望：0 次服务器请求、无扫描日志
#   on      -> library.enabled=true ，期望：>=1 次服务器请求 + 扫描日志（对照组）
#   default -> 不写 enabled 键、保留 servers，期望：按「有服务器配置即开」恢复
param(
    [Parameter(Mandatory = $true)][ValidateSet('off', 'on', 'default')][string]$Mode,
    [int]$Port = 8911,
    [int]$Seconds = 16
)

$ErrorActionPreference = 'Stop'
$exe   = 'D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune\build\Release\Palune.exe'
$base  = 'C:\palune-gate'
$cfg   = Join-Path $base "run-$Mode"
$media = Join-Path $base 'media'
$srvLog = Join-Path $base "server-$Mode.log"
$py    = 'C:\Users\Tyler Zhang\AppData\Local\Doubao\User Data\sandbox_runtime\bases\443d029cf52a32ab98529bf54f395ce1\python\python.exe'
if (-not (Test-Path $py)) { $py = (Get-Command python).Source }
if (Test-Path $srvLog) { [IO.File]::Delete($srvLog) }

if (Test-Path $cfg) { cmd /c rd /s /q "$cfg" }
New-Item -ItemType Directory -Path $cfg -Force | Out-Null
New-Item -ItemType Directory -Path $media -Force | Out-Null
1..5 | ForEach-Object {
    $f = Join-Path $media ("probe-{0}.mp4" -f $_)
    if (-not (Test-Path $f)) { [IO.File]::WriteAllText($f, "not-a-real-video-$_") }
}

# 预置凭据：CredReadW 的 target 名是「service/account」，account 是 media-server:<profileId>
$credTarget = 'Palune/media-server:probe01'
cmd /c "cmdkey /generic:$credTarget /user:probe /pass:probe-token" | Out-Null

$servers = $null
$roots = $null

& $py (Join-Path $base 'make_cfg.py') $Mode "$Port" $media (Join-Path $cfg 'settings.toml')
if ($LASTEXITCODE -ne 0) { throw "settings.toml 生成失败" }

$srv = Start-Process -FilePath $py -ArgumentList @((Join-Path $base 'fake_server.py'), "$Port", "`"$srvLog`"") -PassThru -WindowStyle Hidden
Start-Sleep -Milliseconds 1200

$env:PALUNE_CONFIG_DIR = $cfg
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
$app = Start-Process -FilePath $exe -PassThru
$samples = @()
for ($i = 0; $i -lt 6; $i++) {
    Start-Sleep -Seconds 2
    $conns = @(Get-NetTCPConnection -OwningProcess $app.Id -ErrorAction SilentlyContinue)
    $est = @($conns | Where-Object { $_.State -eq 'Established' })
    $loop = @($est | Where-Object { $_.RemoteAddress -in @('127.0.0.1', '::1') })
    $samples += ("t+{0,2}s 连接={1} 已建立={2} 回环={3} 远端=[{4}]" -f (($i + 1) * 2), $conns.Count, $est.Count, $loop.Count,
        (($est | ForEach-Object { "$($_.RemoteAddress):$($_.RemotePort)" }) -join ','))
}
Start-Sleep -Seconds ([Math]::Max(0, $Seconds - 12))
$alive = -not $app.HasExited
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 800
Stop-Process -Id $srv.Id -Force -ErrorAction SilentlyContinue

$hits = if (Test-Path $srvLog) { (Get-Content $srvLog).Count } else { 0 }
$log = Join-Path $cfg 'logs\palune.log'
$lines = if (Test-Path $log) { Get-Content $log } else { @() }
$scanLines  = @($lines | Where-Object { $_ -match '媒体库索引已发布|媒体库扫描完成' })
$srvLines   = @($lines | Where-Object { $_ -match '媒体服务器媒体库|媒体服务器拉取失败|媒体库适配器' })
$stateLines = @($lines | Where-Object { $_ -match '媒体库已关闭|媒体库已开启' })

Write-Output "===== mode=$Mode ====="
Write-Output ("进程存活到采样结束：" + $alive)
$samples | ForEach-Object { Write-Output ("  " + $_) }
Write-Output ("假服务端请求数：" + $hits)
if ($hits -gt 0) { Get-Content $srvLog | ForEach-Object { Write-Output ("  " + $_) } }
Write-Output ("扫描/索引日志：" + $scanLines.Count + " 条")
$scanLines | ForEach-Object { Write-Output ("  " + $_) }
Write-Output ("服务器拉取日志：" + $srvLines.Count + " 条")
$srvLines | ForEach-Object { Write-Output ("  " + $_) }
Write-Output ("开关状态日志：" + $stateLines.Count + " 条")
$stateLines | ForEach-Object { Write-Output ("  " + $_) }
Write-Output ("日志：" + $log + "（" + $lines.Count + " 行）")

cmd /c "cmdkey /delete:$credTarget" | Out-Null