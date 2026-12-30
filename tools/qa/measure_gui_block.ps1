# T-70 阻塞基线台架：量「GUI 线程等 mpv 核心锁」在真机上的读数。
#
# 为什么要有这个台架：`MpvClient::poll()` 里有一条看门狗（>120ms 就 Log::warn 一行
# 「mpv 轮询阻塞 Xms」），但从没有人把这条日志当成读数收集过——它散在每次走查的日志里，
# 只能靠人眼翻。改线程模型之前必须先有「现在到底多少毫秒、在启动后第几秒」的基线，
# 否则改完无法判断是变好还是变坏，T-71 的「跑前自证机器静」也拿不到阈值。
#
# 用法（仓库根执行）：
#   pwsh -File tools\qa\measure_gui_block.ps1 -Exe build-693\stage-record\bin\Palune.exe `
#        -Media qa\runtime\samples\01-h264-1080p-aac.mp4 -OutDir D:\palune-qa\t70 -Rounds 3
#
# 判据（红/绿只看这两条，其余是旁证）：
#   ① 每轮读数里 >200ms 的事件数必须为 0（T-70 的出口判据之一）
#   ② 台架自身必须先自证机器静：CPU 与磁盘占用不达标直接拒跑（exit 2），不拿负载假红
#     当产品缺陷——T-71 要落的就是这条闸，这里先按同一口径手工实现一遍。
#
# 产物：<OutDir>\roundN\{cfg\logs\palune.log,block.json}、<OutDir>\baseline.json

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$Media,
    [string]$OutDir = 'D:\palune-qa\t70',
    [int]$Rounds = 3,
    [int]$PlaySeconds = 15,
    # 本机常态就有 dockio / 豆包 / ToDesk 等常驻程序，静置时均值约 15~25%，
    # 所以闸设在 35%：还能拦住构建、转码、批量抓帧这类真负载，又不至于永远拒跑。
    [int]$MaxCpuPercent = 35,
    # 磁盘默认不设闸：`PercentDiskTime` 在多请求栈下本来就会超过 100%（本机实测 188%，
    # 且这个数有一半是跑台架自己的日志写出来的），拿它判「机器不静」会永远拒跑。
    # 需要时手工传一个值，否则只当旁证打印。
    [int]$MaxDiskPercent = -1,
    [int]$HardLimitMs = 200,
    [switch]$SkipIdleGate
)

$ErrorActionPreference = 'Stop'

function Get-IdleReading {
    $cpu = $null
    $disk = $null
    try {
        $cpu = [int](Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'" -ErrorAction Stop).PercentProcessorTime
    } catch { }
    try {
        $disk = [int](Get-CimInstance Win32_PerfFormattedData_PerfDisk_PhysicalDisk -Filter "Name='_Total'" -ErrorAction Stop).PercentDiskTime
    } catch { }
    $busy = @()
    foreach ($n in @('msbuild', 'cl', 'cmake', 'ninja', 'csc', 'vctip', 'link')) {
        $p = Get-Process -Name $n -ErrorAction SilentlyContinue
        if ($p) { $busy += "$n x$(@($p).Count)" }
    }
    $top = Get-Process | Sort-Object CPU -Descending | Select-Object -First 3 |
        ForEach-Object { '{0}:{1:N0}s' -f $_.ProcessName, $_.CPU }
    [pscustomobject]@{
        CpuPercent  = $cpu
        DiskPercent = $disk
        BuildTools  = ($busy -join ',')
        TopByCpu    = ($top -join ' ')
    }
}

# 采 5 拍取中位与均值：本机常驻 dockio / 豆包 / ToDesk 等前台程序本身就要吃掉约 20%，
# 单拍最大值会把这种常态尖峰当成「机器不静」，所以判闸用均值，尖峰只作记录。
function Test-Idle {
    $samples = @()
    for ($i = 0; $i -lt 5; $i++) {
        $samples += Get-IdleReading
        if ($i -lt 4) { Start-Sleep -Milliseconds 700 }
    }
    $cpuList = @($samples | ForEach-Object { [int]$_.CpuPercent } | Sort-Object)
    $diskList = @($samples | ForEach-Object { [int]$_.DiskPercent } | Sort-Object)
    $tools = (@($samples | ForEach-Object { $_.BuildTools } | Where-Object { $_ }) | Select-Object -Unique) -join ','
    [pscustomobject]@{
        Cpu      = [int](($cpuList | Measure-Object -Average).Average)
        CpuMax   = $cpuList[-1]
        CpuMin   = $cpuList[0]
        Disk     = [int](($diskList | Measure-Object -Average).Average)
        DiskMax  = $diskList[-1]
        Samples  = ($samples | ForEach-Object { "$($_.CpuPercent)/$($_.DiskPercent)" }) -join ' '
        BuildTools = $tools
        Top      = $samples[-1].TopByCpu
    }
}

$exe = (Resolve-Path -LiteralPath $Exe).Path
$media = (Resolve-Path -LiteralPath $Media).Path
$out = [IO.Path]::GetFullPath($OutDir)
[void]([IO.Directory]::CreateDirectory($out))

$blockRe = [regex]'^(\d{4}-\d{2}-\d{2}T[\d:.]+)[^\]]*\[WARN\]\s+mpv 轮询阻塞 (\d+)ms'

# 自检不过先等 5 秒重采一次（刚关掉的构建/转码要几秒才落下去），最多试 3 次
$idle = $null
for ($try = 1; $try -le 3; $try++) {
    $idle = Test-Idle
    Write-Host ("静机自检（第 {0} 次）：CPU 均值 {1}%（{2}~{3}%）/ 磁盘均值 {4}%（峰值 {5}%）/ 编译进程『{6}』 / 采样 {7}" -f `
            $try, $idle.Cpu, $idle.CpuMin, $idle.CpuMax, $idle.Disk, $idle.DiskMax, $idle.BuildTools, $idle.Samples)
    if ($SkipIdleGate) { break }
    $ok = (-not $idle.BuildTools) -and ($idle.Cpu -le $MaxCpuPercent)
    if ($MaxDiskPercent -ge 0) { $ok = $ok -and ($idle.Disk -le $MaxDiskPercent) }
    if ($ok) { break }
    if ($try -lt 3) { Write-Host "  未达标，等 5 秒重采" -ForegroundColor Yellow; Start-Sleep -Seconds 5 }
}
if (-not $SkipIdleGate) {
    if ($idle.BuildTools) {
        Write-Host "拒跑：有编译进程在跑，读数会混入别人造成的假红" -ForegroundColor Red
        exit 2
    }
    if ($idle.Cpu -gt $MaxCpuPercent) {
        Write-Host ("拒跑：CPU 均值 {0}% 超过上限 {1}%，这时量的阻塞分不清是产品还是别人抢的" -f $idle.Cpu, $MaxCpuPercent) -ForegroundColor Red
        exit 2
    }
    if ($MaxDiskPercent -ge 0 -and $idle.Disk -gt $MaxDiskPercent) {
        Write-Host ("拒跑：磁盘均值 {0}% 超过上限 {1}%" -f $idle.Disk, $MaxDiskPercent) -ForegroundColor Red
        exit 2
    }
}

# 单实例：上一轮的进程还在就会把这一轮挡回旧窗口，读数就串了
Get-Process -Name Palune -ErrorAction SilentlyContinue | ForEach-Object { try { $_.Kill() } catch { } }
Start-Sleep -Milliseconds 600

$measurements = @()
for ($r = 1; $r -le $Rounds; $r++) {
    $dir = Join-Path $out "round$r"
    [void]([IO.Directory]::CreateDirectory($dir))
    $cfg = Join-Path $dir 'cfg'
    [void]([IO.Directory]::CreateDirectory((Join-Path $cfg 'logs')))

    $env:PALUNE_CONFIG_DIR = $cfg
    # 本机没有可用硬件 OpenGL（虚拟显示 + Intel UHD 630 + RX580），必须走软件光栅器，
    # 否则起不来——这和被测的阻塞无关，只是让程序能跑。
    $env:QT_OPENGL = 'software'
    $env:PALUNE_LOG_LEVEL = 'debug'

    $t0 = [DateTime]::Now
    $p = Start-Process -FilePath $exe -ArgumentList @($media) -WorkingDirectory (Split-Path $exe -Parent) -PassThru
    Start-Sleep -Seconds $PlaySeconds
    $alive = -not $p.HasExited
    if ($alive) { try { $p.Kill() } catch { } }
    [void]$p.WaitForExit(5000)

    $log = Join-Path $cfg 'logs\palune.log'
    $events = @()
    $firstLine = $null
    $timeline = [ordered]@{}
    if (Test-Path -LiteralPath $log) {
        foreach ($line in [IO.File]::ReadAllLines($log)) {
            if (-not $firstLine -and $line -match '^\d{4}-\d{2}-\d{2}T') { $firstLine = $line }
            $m = $blockRe.Match($line)
            if ($m.Success) {
                $events += [pscustomobject]@{
                    At     = $m.Groups[1].Value
                    Ms     = [int]$m.Groups[2].Value
                }
            }
            # 启动时间轴一并收下：不给时间轴就分不清「阻塞发生在首帧前」还是「播放中」，
            # 而「启动后 15s 内」这个判据的时间原点正是 firstFrame 前后
            $tl = [regex]::Match($line, '启动时间轴：(\w+) = (\d+)ms')
            if ($tl.Success) { $timeline[$tl.Groups[1].Value] = [int]$tl.Groups[2].Value }
        }
    }

    # 相对「进程启动」的偏移：日志首行比进程启动晚几十毫秒，两段分开报，不混算
    $base = if ($firstLine) { [DateTime]::Parse(($firstLine -split ' ')[0], $null, [Globalization.DateTimeStyles]::RoundtripKind) } else { $t0 }
    foreach ($e in $events) {
        $t = [DateTime]::Parse($e.At, $null, [Globalization.DateTimeStyles]::RoundtripKind)
        $e | Add-Member -NotePropertyName OffsetMs -NotePropertyValue ([int]($t - $base).TotalMilliseconds) -Force
    }

    $maxMs = if ($events.Count) { ($events | Measure-Object -Property Ms -Maximum).Maximum } else { 0 }
    $over = @($events | Where-Object { $_.Ms -gt $HardLimitMs })
    $round = [pscustomobject]@{
        Round       = $r
        Alive       = $alive
        LogBytes    = if (Test-Path -LiteralPath $log) { (Get-Item -LiteralPath $log).Length } else { 0 }
        Events      = $events.Count
        MaxMs       = $maxMs
        OverLimit   = $over.Count
        Timeline    = $timeline
        Details     = $events
    }
    $round | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $dir 'block.json') -Encoding utf8
    $measurements += $round

    Write-Host ("第 {0} 轮：进程存活={1} 日志 {2} B / 阻塞事件 {3} 次 / 最大 {4}ms / 超 {5}ms 的 {6} 次" -f `
            $r, $alive, $round.LogBytes, $round.Events, $round.MaxMs, $HardLimitMs, $round.OverLimit)
    foreach ($e in $events) { Write-Host ("    +{0,6}ms  {1}ms" -f $e.OffsetMs, $e.Ms) }
    $tlText = ($timeline.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)ms" }) -join ' '
    Write-Host ("    时间轴：{0}" -f $(if ($tlText) { $tlText } else { '无（窗口没走到首帧）' }))
    Start-Sleep -Milliseconds 800
}

$all = $measurements | ForEach-Object { $_.Details } | Where-Object { $_ }
$summary = [pscustomobject]@{
    Exe         = $exe
    Media       = $media
    Rounds      = $Rounds
    PlaySeconds = $PlaySeconds
    Idle        = $idle
    TotalEvents = @($all).Count
    MaxMs       = if ($all) { ($all | Measure-Object -Property Ms -Maximum).Maximum } else { 0 }
    OverLimit   = @($all | Where-Object { $_.Ms -gt $HardLimitMs }).Count
    Slowest     = @($all | Sort-Object Ms -Descending | Select-Object -First 5)
    Verdict     = if (@($all | Where-Object { $_.Ms -gt $HardLimitMs }).Count -eq 0) { 'PASS' } else { 'FAIL' }
}
$summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $out 'baseline.json') -Encoding utf8

Write-Host ''
Write-Host ("基线：{0} 轮 × {1}s，阻塞事件合计 {2} 次，最大 {3}ms，超 {4}ms 的 {5} 次 → {6}" -f `
        $Rounds, $PlaySeconds, $summary.TotalEvents, $summary.MaxMs, $HardLimitMs, $summary.OverLimit, $summary.Verdict)
Write-Host ("产物：{0}" -f $out)
if ($summary.Verdict -eq 'PASS') { exit 0 } else { exit 1 }
