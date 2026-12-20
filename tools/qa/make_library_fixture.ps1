# 生成「媒体库长列表」抓图夹具：40 条同构条目，用来拍列表铺到底时的底部让位。
#
# 为什么需要：媒体库读的是真实扫描结果（不是演示数据），空库拍出来永远是一屏居中空态，
# 「列表末行被底部胶囊压住」这类问题在空库上根本不存在，也就永远拍不到。D10/D11（C 抽屉）
# 必须带这套夹具才有判据。
#
# 为什么用 0 字节文件：取证对象是排版，不是缩略图。40 个真空文件会触发 40 次缩略图生成，
# 9s 的抓图点等不完（扫描没结束 = 库里还是空的）；0 字节文件扫描瞬间完成，卡片落占位图，
# 行高与列宽完全一致，正好用来量「内容区底边在哪」。
#
# 用法（仓库根执行）：
#   pwsh -File tools\qa\make_library_fixture.ps1
# 之后跑走查的 D10/D11 场景即可，脚本会把这个目录交给 PALUNE_SHOT_SEED_LIBRARY 加根扫描。
param(
    [string]$Root = 'qa\runtime\lib-40',
    [int]$Count = 40
)

$ErrorActionPreference = 'Stop'

$root = [IO.Path]::GetFullPath($Root, (Get-Location).Path)
if (Test-Path -LiteralPath $root) {
    # 永久删除，不进回收站（目录内只有夹具文件）。
    cmd /c rd /s /q "$root"
}
New-Item -ItemType Directory -Force -Path $root | Out-Null

for ($i = 1; $i -le $Count; $i++) {
    $name = '示例影片 {0:D2}.mp4' -f $i
    [IO.File]::WriteAllBytes((Join-Path $root $name), [byte[]]::new(0))
}

$count = (Get-ChildItem -LiteralPath $root -File).Count
Write-Host ("媒体库夹具就绪：{0}（{1} 个条目）" -f $root, $count)