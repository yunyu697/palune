# 生成「队列长列表」抓图夹具：两级子目录、共 10 个片。
#
# 为什么需要：队列面板读的是真实 PlayQueue（不是演示数据），空态就是空态，
# 靠手点一条条加没法自动化；而「按文件夹分组 + 长列表滚动」恰恰是宽屏最容易出
# 排版问题的形态，没有夹具就永远拍不到。
#
# 用法（仓库根执行）：
#   pwsh -File tools\qa\make_queue_fixture.ps1
# 之后跑走查的 D2 场景即可，脚本会把这套夹具交给 PALUNE_SHOT_SEED_QUEUE 递归铺队列。
param(
    [string]$Root = 'qa\runtime\wide-queue',
    [string]$Sample = 'qa/runtime/samples/03-h264-480p-aac.mp4'
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $Sample)) {
    throw "缺少样本：$Sample（先跑 python tools/qa/gen_samples.py --out qa/runtime/samples）"
}

$root = [IO.Path]::GetFullPath($Root, (Get-Location).Path)
if (Test-Path -LiteralPath $root) {
    # 永久删除，不进回收站（目录内只有夹具副本）。
    cmd /c rd /s /q "$root"
}
New-Item -ItemType Directory -Force -Path (Join-Path $root '第一季') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $root '花絮') | Out-Null

$season = @('第01集-开场.mp4', '第02集-夜航.mp4', '第03集-回声.mp4',
            '第04集-断线.mp4', '第05集-归途.mp4', '第06集-终章.mp4')
$extras = @('花絮-01.mp4', '花絮-02.mp4', '花絮-03.mp4', '花絮-04.mp4')

foreach ($name in $season) { Copy-Item -LiteralPath $Sample -Destination (Join-Path $root "第一季\$name") }
foreach ($name in $extras) { Copy-Item -LiteralPath $Sample -Destination (Join-Path $root "花絮\$name") }

$count = (Get-ChildItem -LiteralPath $root -Recurse -File).Count
Write-Host ("队列夹具就绪：{0}（{1} 个文件，2 个文件夹）" -f $root, $count)