# 一次性把体验走查需要的样本与夹具铺好（幂等，重复跑不重复生成）。
#
# 为什么需要这个脚本：走查（tools/qa/run_experience_audit.ps1）依赖三类东西——
#   1) qa/runtime/samples 里 20 个 ffmpeg 合成样本（gen_samples.py）
#   2) qa/runtime/wide-queue 队列长列表夹具（make_queue_fixture.ps1）
#   3) qa/runtime/lib-40 媒体库长列表夹具（make_library_fixture.ps1）
# 这三样都不入仓（样本是二进制、夹具是壳目录），谁清过一次 qa/runtime，走查就会在
# 预检处直接死掉。以前只能靠人记住「先跑哪两条命令」，漏了就是整轮空跑。这里把三样
# 合并成一条命令，走查脚本自己在缺料时调用本脚本。
#
# 用法（仓库根执行）：
#   pwsh -File tools\qa\provision_samples.ps1            # 缺什么补什么
#   pwsh -File tools\qa\provision_samples.ps1 -Force     # 全部重做
param(
    [string]$RuntimeDir = 'qa\runtime',
    [switch]$Force
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$runtime = [IO.Path]::GetFullPath($RuntimeDir, $repo)
$samples = Join-Path $runtime 'samples'
$queueFixture = Join-Path $runtime 'wide-queue'
$libFixture = Join-Path $runtime 'lib-40'

# 走查预检认的六个样本，缺任何一个都算没铺好。
$required = @(
    '01-h264-1080p-aac.mp4',
    '13-h264-1080p-subtitle.mkv',
    '24-h264-1080p-dualsub.mkv',
    '21-h264-480p-long60s.mp4',
    '22-chapters-480p.mkv',
    '23-subs-480p.mkv'
)

function Test-Samples {
    foreach ($r in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $samples $r))) { return $false }
    }
    return $true
}

Write-Host ("样本根：{0}" -f $runtime)

# ---- 1. 媒体样本 ----
if ($Force -or -not (Test-Samples)) {
    $python = Get-Command python -ErrorAction SilentlyContinue
    if (-not $python) { throw "未找到 python，无法生成媒体样本（qa/runtime/samples）" }
    if (-not (Get-Command ffmpeg -ErrorAction SilentlyContinue)) {
        throw "未找到 ffmpeg，无法生成媒体样本（gen_samples.py 全靠 ffmpeg 合成）"
    }
    New-Item -ItemType Directory -Force -Path $samples | Out-Null
    $genArgs = @((Join-Path $PSScriptRoot 'gen_samples.py'), '--out', $samples)
    if ($Force) { $genArgs += '--force' }
    & $python.Source @genArgs
    if ($LASTEXITCODE -ne 0) { throw "gen_samples.py 失败（退出码 $LASTEXITCODE）" }
    if (-not (Test-Samples)) { throw "gen_samples.py 跑完仍缺样本，检查上面它的输出：$samples" }
    Write-Host "媒体样本就绪"
} else {
    Write-Host "媒体样本已存在，跳过（-Force 可重做）"
}

# ---- 2. 队列夹具（依赖 03 号样本，由 gen_samples.py 一起产出）----
# 夹具脚本的 -Sample 默认值是「相对仓库根」的路径，这里一律给绝对路径：
# 走查脚本会从任意工作目录调本脚本，相对路径会解析不到样本。
if ($Force -or -not (Test-Path -LiteralPath $queueFixture)) {
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'make_queue_fixture.ps1') `
        -Root $queueFixture -Sample (Join-Path $samples '03-h264-480p-aac.mp4')
    if ($LASTEXITCODE -ne 0) { throw "make_queue_fixture.ps1 失败（退出码 $LASTEXITCODE）" }
} else {
    Write-Host "队列夹具已存在，跳过"
}

# ---- 3. 媒体库夹具 ----
if ($Force -or -not (Test-Path -LiteralPath $libFixture)) {
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'make_library_fixture.ps1') -Root $libFixture
    if ($LASTEXITCODE -ne 0) { throw "make_library_fixture.ps1 失败（退出码 $LASTEXITCODE）" }
} else {
    Write-Host "媒体库夹具已存在，跳过"
}

$nSamples = (Get-ChildItem -LiteralPath $samples -File -ErrorAction SilentlyContinue).Count
$nQueue = (Get-ChildItem -LiteralPath $queueFixture -Recurse -File -ErrorAction SilentlyContinue).Count
$nLib = (Get-ChildItem -LiteralPath $libFixture -File -ErrorAction SilentlyContinue).Count
Write-Host ("就绪：samples {0} 个 / wide-queue {1} 个 / lib-40 {2} 个" -f $nSamples, $nQueue, $nLib)