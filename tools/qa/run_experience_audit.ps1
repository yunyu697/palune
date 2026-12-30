# Palune 体验走查（task-chain audit）
#
# 目的：把"体验不好"落成可核对的截图与数字——每条真实任务链按步骤抓图，记录
#       从启动到可抓图耗时、是否产出、进程是否早退。
#
# 用法：
#   pwsh -File tools/qa/run_experience_audit.ps1                      # 跑全部场景
#   pwsh -File tools/qa/run_experience_audit.ps1 -Only '^A'           # 只跑 A 链
#   pwsh -File tools/qa/run_experience_audit.ps1 -OutDir <dir>
#
# 两种抓图方式（见场景表 Mode）：
#   qml —— 走应用内 --ui-capture，只截 QML 覆盖层：面板、设置窗、二级菜单可靠；
#          视频画面由 mpv 独立子窗承载，因此播放态会是纯黑（这本身是取证边界）。
#   os  —— 用系统级窗口截图，包含 mpv 视频子窗与控件条，用于播放态画面（逐帧 / 字幕样式）。
#          控件显隐不进 os：鼠标此刻在哪儿由不得脚本，判据会随桌面状态漂移（见 T 链）。
#
# 依赖：build/Release/Palune.exe、qa/runtime/samples 里的样本。
# 产物：<OutDir>/<场景>.png、results.json、summary.md。

[CmdletBinding()]
param(
    [string]$RepoRoot = (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent),
    [string]$Exe,
    [string]$OutDir,
    [string]$Only = '',
    [int]$ShotWidth = 1440,
    [int]$ShotHeight = 900,
    [string]$ConfigDir,
    [switch]$KeepConfig,
    [switch]$UpdateStartupBaseline
)

$ErrorActionPreference = 'Stop'

# -RepoRoot 要绝对化：传 `.` 时样本路径会变成相对路径，而应用是拿自己的 exe 目录当工作目录去
# 解析媒体参数的，`./qa/runtime/samples/x.mp4` 会落到 `<exe 所在目录>\qa\...`（不存在）。
# 2026-12-30 的走查 I3 就是这么红的：产品侧日志写着 Cannot open file … No such file or directory，
# 场景却把「截图失败」记在了产品头上，差点被当成截图能力坏了两周的证据。
if (Test-Path -LiteralPath $RepoRoot) {
    $RepoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path
} else {
    throw "仓库根不存在：$RepoRoot"
}

if (-not $Exe) { $Exe = Join-Path $RepoRoot 'build\Release\Palune.exe' }
if (-not $OutDir) { $OutDir = Join-Path $RepoRoot 'docs\evidence\experience-audit\2026-12-15' }
if (-not (Test-Path -LiteralPath $Exe)) { throw "找不到可执行文件：$Exe" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# 走查必须跑在独立 profile 里：默认配置目录是 %APPDATA%\Palune，抓图会改主题、写 recent、
# 动窗口记忆——等于拿用户的真实配置当测试夹具，每轮都要人工回滚。这里用
# PALUNE_CONFIG_DIR 指到仓库内的 qa\cfg-audit，跑完删掉重建即可，不碰用户目录。
if (-not $ConfigDir) { $ConfigDir = Join-Path $RepoRoot 'qa\cfg-audit' }
$ConfigDir = [IO.Path]::GetFullPath($ConfigDir, (Get-Location).Path)
if (-not $KeepConfig -and (Test-Path -LiteralPath $ConfigDir)) {
    # 永久删除，不进回收站（目录内只有走查期间生成的配置与日志）。
    cmd /c rd /s /q "$ConfigDir"
}
New-Item -ItemType Directory -Force -Path $ConfigDir | Out-Null
# 进程级也设一份，保证未被 -Environment 覆盖到的子进程同样走隔离目录。
$env:PALUNE_CONFIG_DIR = $ConfigDir
Write-Host ("配置目录（隔离）：{0}" -f $ConfigDir)

$sample1080 = Join-Path $RepoRoot 'qa\runtime\samples\01-h264-1080p-aac.mp4'
$sampleSub = Join-Path $RepoRoot 'qa\runtime\samples\13-h264-1080p-subtitle.mkv'
# 双字幕样本：在 13 号基础上再挂一条英文字幕轨（内嵌两条 sub），
# 字幕菜单的「第二字幕」段只有 ≥2 条字幕轨时才出现。
$sampleDualSub = Join-Path $RepoRoot 'qa\runtime\samples\24-h264-1080p-dualsub.mkv'
# 长片：A-B 端点、截图时间码需要片子明显长于动作时间（8s 的样本会被夹到片尾）。
$sampleLong = Join-Path $RepoRoot 'qa\runtime\samples\21-h264-480p-long60s.mp4'
# 章节样本 / 字幕默认打开的样本：A7 的「有章节」态与 A6 的「样式改到画面」都缺它俩。
$sampleChapters = Join-Path $RepoRoot 'qa\runtime\samples\22-chapters-480p.mkv'
$sampleSubs = Join-Path $RepoRoot 'qa\runtime\samples\23-subs-480p.mkv'
# 样本与夹具都不入仓（二进制 / 壳目录），被清过一次这里就会缺料。缺料时先自动铺一遍，
# 铺完再判：静默带缺料跑下去等于整轮空跑，所以下面仍然会硬失败。
$needSamples = -not (Test-Path -LiteralPath $sample1080) -or
               -not (Test-Path -LiteralPath $sampleDualSub) -or
               -not (Test-Path -LiteralPath $sampleChapters) -or
               -not (Test-Path -LiteralPath $sampleSubs)
$needFixtures = -not (Test-Path -LiteralPath (Join-Path $RepoRoot 'qa\runtime\wide-queue')) -or
                -not (Test-Path -LiteralPath (Join-Path $RepoRoot 'qa\runtime\lib-40'))
if ($needSamples -or $needFixtures) {
    Write-Host "样本/夹具不全，先跑 tools/qa/provision_samples.ps1 补齐..."
    & pwsh -NoProfile -File (Join-Path $PSScriptRoot 'provision_samples.ps1') -RuntimeDir 'qa\runtime'
    if ($LASTEXITCODE -ne 0) { throw "样本铺设失败（provision_samples.ps1 退出码 $LASTEXITCODE），走查不能空跑" }
}
if (-not (Test-Path -LiteralPath $sample1080)) { throw "缺少样本：$sample1080（先跑 pwsh -File tools\qa\provision_samples.ps1）" }
if (-not (Test-Path -LiteralPath $sampleDualSub)) { throw "缺少双字幕样本：$sampleDualSub（先跑 pwsh -File tools\qa\provision_samples.ps1）" }
if (-not (Test-Path -LiteralPath $sampleChapters)) { throw "缺少章节样本：$sampleChapters（先跑 pwsh -File tools\qa\provision_samples.ps1）" }
if (-not (Test-Path -LiteralPath $sampleSubs)) { throw "缺少字幕样本：$sampleSubs（先跑 pwsh -File tools\qa\provision_samples.ps1）" }

# 限速 HTTP 场景要用 python 起 tools/qa/slow_http.py。找不到就只在跑到该场景时报错，
# 不影响其它链的走查（有人只跑 A~J 时不该被 python 拦下）。
$PyExe = $env:PALUNE_PYTHON
$PyLead = @()
if (-not $PyExe -or -not (Test-Path -LiteralPath $PyExe)) {
    $PyExe = $null
    # py.exe 是启动器，默认版本不一定存在，必须显式 -3；python/python3 直接用。
    foreach ($cand in @('python', 'python3')) {
        $cmd = Get-Command $cand -ErrorAction SilentlyContinue
        if ($cmd -and $cmd.Source) { $PyExe = $cmd.Source; break }
    }
    if (-not $PyExe) {
        $cmd = Get-Command 'py' -ErrorAction SilentlyContinue
        if ($cmd -and $cmd.Source) { $PyExe = $cmd.Source; $PyLead = @('-3') }
    }
}

# ---- 系统级窗口截图 ----
Add-Type -AssemblyName System.Drawing
if (-not ('Win32Rect' -as [type])) {
    Add-Type -Namespace QA -Name Win32Rect -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)]
public struct RECT { public int Left, Top, Right, Bottom; }
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
'@
}

function Save-WindowShot {
    param([System.Diagnostics.Process]$Proc, [string]$Png, [int]$TimeoutMs = 8000)
    $handle = [IntPtr]::Zero
    $deadline = (Get-Date).AddMilliseconds($TimeoutMs)
    while ((Get-Date) -lt $deadline) {
        $Proc.Refresh()
        if ($Proc.HasExited) { break }
        if ($Proc.MainWindowHandle -ne [IntPtr]::Zero) { $handle = $Proc.MainWindowHandle; break }
        Start-Sleep -Milliseconds 150
    }
    if ($handle -eq [IntPtr]::Zero) { return $false }
    [QA.Win32Rect]::SetForegroundWindow($handle) | Out-Null
    Start-Sleep -Milliseconds 500
    $rect = New-Object QA.Win32Rect+RECT
    if (-not [QA.Win32Rect]::GetWindowRect($handle, [ref]$rect)) { return $false }
    $w = $rect.Right - $rect.Left; $h = $rect.Bottom - $rect.Top
    if ($w -le 0 -or $h -le 0) { return $false }
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bmp.Size)
    $bmp.Save($Png, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    return $true
}

# 场景表：Id / 链 / 说明 / 主题 / 面板 / 动作 / 打开文件 / 环境变量 / 抓图方式 / 等待毫秒
$scenarios = @(
    @{ Id = 'A1-空态启动';     Chain = 'A 本地播放';     Title = '冷启动空态（第一次打开看到什么）';        Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'A2-播放中';       Chain = 'A 本地播放';     Title = '打开 1080p 样本播放中（系统级截图）';      Theme = 'A'; Panel = ''; Actions = ''; Open = $sample1080; Env = @{}; Mode = 'os'; Wait = 5000 }
    @{ Id = 'A3-字幕菜单';     Chain = 'A 本地播放';     Title = '播放中打开字幕轨二级菜单';                Theme = 'A'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'A3b-字幕菜单B';   Chain = 'E 三主题一致';   Title = '播放中打开字幕轨二级菜单（主题 B）';      Theme = 'B'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'A3c-字幕菜单C';   Chain = 'E 三主题一致';   Title = '播放中打开字幕轨二级菜单（主题 C）';      Theme = 'C'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 1.2.2 画面方向：比例弹层里新增「画面方向」分组（逆/顺 90°、左右镜像、复位）。
    # 三个主题各一张，另加一张窄窗——弹层行数翻了近一倍，高度是否越界只能靠图看。
    @{ Id = 'M1-比例方向菜单A'; Chain = 'M 画面方向'; Title = '播放中打开画面比例弹层（含画面方向分组，主题 A）'; Theme = 'A'; Panel = ''; Actions = 'showAspectMenu'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'M2-比例方向菜单B'; Chain = 'M 画面方向'; Title = '播放中打开画面比例弹层（含画面方向分组，主题 B）'; Theme = 'B'; Panel = ''; Actions = 'showAspectMenu'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'M3-比例方向菜单C'; Chain = 'M 画面方向'; Title = '播放中打开画面比例弹层（含画面方向分组，主题 C）'; Theme = 'C'; Panel = ''; Actions = 'showAspectMenu'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'M4-比例方向菜单-窄窗'; Chain = 'M 画面方向'; Title = '画面比例弹层（660×500 窄窗）：分组不被窗口上沿吃掉'; Theme = 'A'; Panel = ''; Actions = 'showAspectMenu'; Open = $sample1080; Size = '660x500'; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 1.3.0 双字幕：字幕菜单多出「第二字幕」一段（关闭行 + 非主字幕轨），
    # 三主题各一张；窄窗那张专门看两段列表叠起来之后弹层是否越界。
    @{ Id = 'N1-双字幕菜单A'; Chain = 'N 双字幕'; Title = '播放中打开字幕菜单（双字幕样本，主题 A）'; Theme = 'A'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleDualSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N2-双字幕菜单B'; Chain = 'N 双字幕'; Title = '播放中打开字幕菜单（双字幕样本，主题 B）'; Theme = 'B'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleDualSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N3-双字幕菜单C'; Chain = 'N 双字幕'; Title = '播放中打开字幕菜单（双字幕样本，主题 C）'; Theme = 'C'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleDualSub; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N4-双字幕菜单-窄窗'; Chain = 'N 双字幕'; Title = '字幕菜单两段列表（660×500 窄窗）：弹层不越界、不压控制条'; Theme = 'A'; Panel = ''; Actions = 'showTrackMenu:subtitle'; Open = $sampleDualSub; Size = '660x500'; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N5-设置字幕页-窄窗'; Chain = 'N 双字幕'; Title = '设置 → 字幕页（560 窄窗）：新增「第二字幕位置」行不挤坏排版'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '3'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N6-设置字幕页-窄窗下半'; Chain = 'N 双字幕'; Title = '设置 → 字幕页（560 窄窗，滚到 700）：底部位置 8% 与第二字幕位置 18% 两行相邻、hint 完整'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '3'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '700' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'N7-设置字幕页-宽窗下半'; Chain = 'N 双字幕'; Title = '设置 → 字幕页（1020 宽窗，滚到 800）：第二字幕位置行在宽窗的样子（hint 不折行）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '3'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '800' }; Mode = 'qml'; Wait = 0 }
    # O 链：音频直通（SPDIF/HDMI）——设置页要能看见开关与「只对功放有效」的说明。
    @{ Id = 'O1-设置音频页-宽窗'; Chain = 'O 音频直通'; Title = '设置 → 音频页（1020 宽窗）：输出段出现「音频直通（SPDIF / HDMI）」开关与说明'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'O2-设置音频页-窄窗'; Chain = 'O 音频直通'; Title = '设置 → 音频页（560 窄窗，滚到 260）：直通行与三行说明不挤出屏幕、开关不被裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '260' }; Mode = 'qml'; Wait = 0 }
    # P 链：响度处理两行（归一化 / 夜间模式）——设置页要能看见两个开关与各自口径。
    @{ Id = 'P1-设置响度段-宽窗'; Chain = 'P 响度'; Title = '设置 → 音频页（1020 宽窗，滚到 520）：响度段两个开关与说明完整'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '520' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'P2-设置响度段-窄窗'; Chain = 'P 响度'; Title = '设置 → 音频页（560 窄窗，滚到 660）：响度段两行与多行说明不挤出屏幕、开关不被裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '660' }; Mode = 'qml'; Wait = 0 }
    # Q 链：系统媒体控制（Windows SMTC）。开关并进「通用 → 启动与系统」段的段首
    # （原独立「系统集成」段只剩这一行，已合并），位置仍在页中后段，
    # 必须两档都滚到可见处；窄窗重点看 hint 折行后开关有没有被裁。
    @{ Id = 'Q1-设置系统媒体控制-宽窗'; Chain = 'Q 系统媒体'; Title = '设置 → 通用页（1020 宽窗）：启动与系统段的「系统媒体控制」一行与说明'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '300' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Q2-设置系统媒体控制-窄窗'; Chain = 'Q 系统媒体'; Title = '设置 → 通用页（560 窄窗，滚到 490）：段标题从顶边开始，行、开关与说明全在屏内，开关不被右侧裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '490' }; Mode = 'qml'; Wait = 0 }
    # R 链：均衡器（音色预设）。段在音频页最末，宽窄两档都要滚到「均衡器」标题与
    # 「音色预设」行同时可见；R3 用 SeedSettings 把 audio.eq 预置成 vocal，
    # 拍的是「持久化值读回来会显示成人声清晰」——这是选中态的唯一可复现拍法。
    @{ Id = 'R1-设置均衡器-宽窗'; Chain = 'R 均衡器'; Title = '设置 → 音频页（1020 宽窗，滚到 700）：「均衡器」段与「音色预设」行、说明、参数入口完整'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '700' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'R2-设置均衡器-窄窗'; Chain = 'R 均衡器'; Title = '设置 → 音频页（560 窄窗，滚到 660）：响度段与均衡器段同屏，音色预设行与三行说明不挤出、值不被裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'R3-设置均衡器-已选人声清晰'; Chain = 'R 均衡器'; Title = '设置 → 音频页（560 窄窗，滚到 660）：预置 audio.eq=vocal 后音色预设显示「人声清晰」'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '560x470'; SeedSettings = @{ 'audio.eq' = 'vocal' }; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'A4-媒体库面板';   Chain = 'A 本地播放';     Title = '播放中打开媒体库面板（无来源时的空态）';  Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'A5-设置字幕页';   Chain = 'A 本地播放';     Title = '设置 → 字幕页（字幕样式可调项）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '3' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'B1-媒体库设置页'; Chain = 'B 本地媒体库';   Title = '设置 → 媒体库页（添加目录入口）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '6' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'C1-服务器列表';   Chain = 'C NAS 连接';     Title = '设置 → 媒体库 → 媒体服务器（添加入口）';  Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_LIBRARY = 'servers'; PALUNE_SHOT_SETTINGS_HEIGHT = '820' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'C2-Plex登录态';   Chain = 'C NAS 连接';     Title = 'Plex 登录态与服务器信息展示';             Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_LIBRARY = 'plex'; PALUNE_SHOT_SETTINGS_HEIGHT = '820' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D1-播放队列';     Chain = 'D 队列';         Title = '打开播放队列（空态）';                    Theme = 'A'; Panel = ''; Actions = 'openQueue'; Open = ''; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 宽屏长列表 + 按文件夹分组：队列面板读的是真实 PlayQueue，空态拍不出「分组 + 滚动」，
    # 所以用一个夹具目录（两级子目录、共 10 个片）现场铺队列，见 AppController 的
    # PALUNE_SHOT_SEED_QUEUE。夹具由 tools/qa/make_queue_fixture.ps1 生成。
    @{ Id = 'D2-队列长列表分组'; Chain = 'D 队列'; Title = '宽屏打开播放队列（10 条、两级文件夹分组、列表可滚动）'; Theme = 'A'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 让位方式两档 × 三主题（2026-12-20）：`[ui] panelDock` 以前只有 A 的队列会真挤压，
    # B/C 上画面让了 360 而面板还浮着（右缘一条空带）。现在挤压列在三主题都成立，
    # 所以按「B/C 各拍挤压与悬浮一对」取证；A 的两档图在 docs/evidence/dock-modes-2026-12-20/。
    @{ Id = 'D3-队列B挤压'; Chain = 'D 队列'; Title = '主题 B：打开播放队列（挤压档 = 贴右缘通高列，顶栏与控制条让出列宽）'; Theme = 'B'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D4-队列B悬浮'; Chain = 'D 队列'; Title = '主题 B：打开播放队列（悬浮档 = 卡片浮在画面上，视频保持整幅）'; Theme = 'B'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D5-队列C挤压'; Chain = 'D 队列'; Title = '主题 C：打开播放队列（挤压档 = 贴右缘通高列，胶囊与控制条一起左收）'; Theme = 'C'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D6-队列C悬浮'; Chain = 'D 队列'; Title = '主题 C：打开播放队列（悬浮档 = 卡片浮在画面上，胶囊居中不动）'; Theme = 'C'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 媒体库的两档（D7/D8）与「挤压对库不生效」的旁证（D9/D10）。
    # 库只有 A 是右侧常驻列（B 居中模态、C 抽屉），判定见 qml/components/Dock.js；
    # D9/D10 拍的正是「选了挤压，库仍是居中/抽屉」——这是设计口径，不是缺陷，
    # 没有这两张，后面很容易有人把它当 bug 又改回去。
    @{ Id = 'D7-库A挤压'; Chain = 'D 队列'; Title = '主题 A：打开媒体库（挤压档 = 贴右缘通高列，控制条与窗控让出列宽）'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D8-库A悬浮'; Chain = 'D 队列'; Title = '主题 A：打开媒体库（悬浮档 = 滑出栏浮在画面上，控制条满宽）'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D9-库B挤压'; Chain = 'D 队列'; Title = '主题 B：选了挤压打开媒体库（库是居中模态，按设计不让位，控制条仍满宽）'; Theme = 'B'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D10-库C挤压'; Chain = 'D 队列'; Title = '主题 C：选了挤压打开媒体库（库是抽屉，按设计不让位，胶囊居中不动）'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # D11：C 的库也要成对。C 的抽屉是全高、胶囊画在它上层，两档的区别不在面板宽度
    # 而在「抽屉里的内容有没有让开胶囊」——只有一张图时，那条底内距是多是少都看不出来。
    # 两张都带 lib-40（40 条），否则空库拍出来是一屏居中空态，列表压根没铺到底。
    @{ Id = 'D11-库C悬浮'; Chain = 'D 队列'; Title = '主题 C：悬浮档打开媒体库（抽屉内容底部让开控制条胶囊，末行不被压住）'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # D12/D13：同一副抽屉，换成**列表/表格**视图（`library.viewMode=list`，持久化项）。
    # 海报墙一行是一整块，被压住是「少了半张卡」；列表一行只有行高 64，被压住是
    # 「最后一行读不全、行间分隔线被胶囊截断」，是两种不同的观感，必须各拍一张。
    @{ Id = 'D12-库C列表挤压'; Chain = 'D 队列'; Title = '主题 C：挤压档 + 列表视图打开媒体库（列表末行完整、行底线不被胶囊截断）'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D13-库C列表悬浮'; Chain = 'D 队列'; Title = '主题 C：悬浮档 + 列表视图打开媒体库（与 D12 同几何，证明让位与档位无关）'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'float'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # D14–D18：把「形态 × 主题 × 档位 × 窗宽」这张表一次补满。此前只有 C 的两档（宽窗），
    # 剩下三个空白正是最容易被列表列宽放倒的组合：A 的挤压列只有 360（紧凑 240），
    # 列表要在这条窄列里放 预览/名称/格式/大小 四项；B 是居中模态、宽度与窗口绑定；
    # 窄窗（< bpCompact 720）走的是另一条底内距与另一套列宽预算。
    @{ Id = 'D14-库A列表挤压'; Chain = 'D 队列'; Title = '主题 A：挤压档 + 列表视图（列宽 360 下列表四列是否被裁）'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D15-库A列表悬浮'; Chain = 'D 队列'; Title = '主题 A：悬浮档 + 列表视图（352 滑出栏下列表四列）'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'float'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D16-库B列表挤压'; Chain = 'D 队列'; Title = '主题 B：列表视图（居中模态，四列 + 两列日期目录都要排下）'; Theme = 'B'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D17-库C列表窄窗'; Chain = 'D 队列'; Title = '主题 C：660 窄窗 + 请求列表（矮窗禁用列表：回退海报、列表 chip 置灰、一行说明出处）'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x500'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D18-库A列表窄窗'; Chain = 'D 队列'; Title = '主题 A：660 窄窗 + 挤压档 + 请求列表（回退海报；两条回退原因合成一行，不各占一行）'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x500'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze'; 'library.viewMode' = 'list' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # D19–D21：矩阵原来只在 660 窄窗覆盖了 A/C 的列表，海报墙 660、队列 660、B 主题 660 三格没拍过。
    # 「静默回退 / 元素被切」最爱藏在这三格——D18 那个工具行溢出就是从这儿找出来的。
    @{ Id = 'D19-库A海报窄窗'; Chain = 'D 队列'; Title = '主题 A：660 窄窗 + 挤压档 + 海报墙，卡片不被顶栏与控制条挤没、回退提示出现'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x500'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D20-队列B窄窗挤压'; Chain = 'D 队列'; Title = '主题 B：660 窄窗 + 挤压档打开播放队列（列宽被夹到 240），行内标题与动作键互不压'; Theme = 'B'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; Size = '660x500'; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D21-库B海报窄窗'; Chain = 'D 队列'; Title = '主题 B：660 窄窗 + 海报墙（居中模态宽 564），工具行不折、卡片不出窗'; Theme = 'B'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x500'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'squeeze' }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
@{ Id = 'D22-队列时长列'; Chain = 'D 队列'; Title = '主题 A：宽屏队列 + 观看历史（播过的条目右侧标出时长，未知留空），标题/时长/动作键三段不互压'; Theme = 'A'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedQueue = 'qa\runtime\wide-queue'; SeedHistory = @{ 'qa\runtime\wide-queue\第一季\第02集-夜航.mp4' = @(95, 1445); 'qa\runtime\wide-queue\第一季\第03集-回声.mp4' = @(3723, 3723) }; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # 顶栏导航组（2026-12-21 补）：B 的两枚面板入口长在顶栏、不参与控制条容量账本，
    # 但以前只有「媒体库」带 !compact，「播放队列」没有——紧凑模式下同一个导航组
    # 一半有一半没有。D23 拍紧凑档（560，CompactController 默认断点即 560 以下），
    # D24 拍宽窗，两格都要求两枚同时在、且不压右侧窗控。
    @{ Id = 'D23-顶栏入口紧凑'; Chain = 'D 队列'; Title = '主题 B：560 紧凑档，顶栏「媒体库 / 播放队列」两枚都在，不压右侧窗控'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '560x470'; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'D24-顶栏入口宽窗'; Chain = 'D 队列'; Title = '主题 B：1440 宽窗，顶栏两枚面板入口与右侧检查器同屏，不与窗控重叠'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'E1-主题A同态';    Chain = 'E 三主题一致';   Title = '播放中 + 媒体库面板（主题 A）';           Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'E2-主题B同态';    Chain = 'E 三主题一致';   Title = '播放中 + 媒体库面板（主题 B）';           Theme = 'B'; Panel = ''; Actions = 'openLibrary'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'E3-主题C同态';    Chain = 'E 三主题一致';   Title = '播放中 + 媒体库面板（主题 C）';           Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sample1080; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 设置页排版专项（2026-12-16 补）：小屏把设置窗压到 560 逻辑宽是缺陷高发区，
    # 通用页此前根本没有抓图场景，导致「标题被裁 + 卡片钻到滚动条下面」漏检。
    @{ Id = 'F1-设置通用页-标准';   Chain = 'F 设置排版'; Title = '设置 → 通用页（标准窗，主题 A）';           Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F2-设置通用页-小窗';   Chain = 'F 设置排版'; Title = '设置 → 通用页（560 窄窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F3-设置通用页-滚后切页'; Chain = 'F 设置排版'; Title = '设置 → 通用页（先滚到底再切页，验证回顶）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL = '1' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F4-设置通用页-小窗B';  Chain = 'F 设置排版'; Title = '设置 → 通用页（560 窄窗，主题 B）';         Theme = 'B'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F5-设置通用页-小窗C';  Chain = 'F 设置排版'; Title = '设置 → 通用页（560 窄窗，主题 C）';         Theme = 'C'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F6-设置存储页-滚后切页'; Chain = 'F 设置排版'; Title = '设置 → 存储页（先滚到底再切页，验证回顶）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '7'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL = '1' }; Mode = 'qml'; Wait = 0 }
    # 其余设置页此前也没有场景，按「一页一行场景」补齐（标准窗 + 560 窄窗各一张）
    @{ Id = 'F7-设置播放页-标准';   Chain = 'F 设置排版'; Title = '设置 → 播放页（标准窗，主题 A）';           Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '2'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F8-设置播放页-小窗';   Chain = 'F 设置排版'; Title = '设置 → 播放页（560 窄窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '2'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F9-设置字幕页-小窗';   Chain = 'F 设置排版'; Title = '设置 → 字幕页（560 窄窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '3'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F10-设置音频页-标准';  Chain = 'F 设置排版'; Title = '设置 → 音频页（标准窗，主题 A）';           Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F11-设置音频页-小窗';  Chain = 'F 设置排版'; Title = '设置 → 音频页（560 窄窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F12-设置快捷键页-标准'; Chain = 'F 设置排版'; Title = '设置 → 快捷键页（标准窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '5'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F13-设置快捷键页-小窗'; Chain = 'F 设置排版'; Title = '设置 → 快捷键页（560 窄窗，主题 A）';       Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '5'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F14-设置媒体库页-小窗'; Chain = 'F 设置排版'; Title = '设置 → 媒体库页（560 窄窗，主题 A）';       Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F15-设置关于页-标准';  Chain = 'F 设置排版'; Title = '设置 → 关于页（标准窗，主题 A）';           Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '8'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '660' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F16-设置关于页-小窗';  Chain = 'F 设置排版'; Title = '设置 → 关于页（560 窄窗，主题 A）';         Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '8'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F17-设置媒体库页-滚后切页'; Chain = 'F 设置排版'; Title = '设置 → 媒体库页（先滚到底再切页，验证回顶）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL = '1' }; Mode = 'qml'; Wait = 0 }
    # 「文件关联」独立成页后（此前挤在通用页的系统集成段）单页比自己长：两串格式清单
    # 各十来行，窄窗必然要滚，因此按「标准 / 窄窗 / 滚后切页」三张取证。
    @{ Id = 'F18-设置文件关联页-标准'; Chain = 'F 设置排版'; Title = '设置 → 文件关联页（1020 宽窗）：默认播放器段 + 视频/音频两串格式行'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '1'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F19-设置文件关联页-小窗'; Chain = 'F 设置排版'; Title = '设置 → 文件关联页（560 窄窗）：格式行不折行、关联按钮不被右侧裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '1'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'F20-设置文件关联页-滚后切页'; Chain = 'F 设置排版'; Title = '设置 → 文件关联页（先滚到底再切页，验证回顶）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '1'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_SETTINGS_SCROLL = '1' }; Mode = 'qml'; Wait = 0 }
    # 侧栏打开方式那行的 hint 里有门槛数字（780 / 352 / 420），数字全部由 Dock.js 算出来，
    # 但「算出来之后在 1020 宽窗里排几行、开关还在不在屏内」只有拍图能验（F14 是 560 窄窗版）。
    @{ Id = 'F21-侧栏打开方式行-标准'; Chain = 'F 设置排版'; Title = '设置 → 媒体库页（1020 宽窗，滚到 300）：「侧栏打开方式」hint 含 780/352/420 三个数，开关不被裁'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900'; PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '300' }; Mode = 'qml'; Wait = 0 }
    # G 链：媒体库关闭形态（产品默认值）。关掉后必须是「一台干净播放器」，
    # 而不是「少了几块东西的播放器」——入口消失、页签消失、页号不漂移。
    @{ Id = 'G1-关库-通用页';    Chain = 'G 媒体库可关闭'; Title = '媒体库关闭 → 设置通用页（开关在「媒体库（可选）」组，默认关）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '820'; PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'G2-关库-页签只有八项'; Chain = 'G 媒体库可关闭'; Title = '媒体库关闭 → 设置页签只剩 8 项（无「媒体库」），560 窄窗'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'G3-关库-存储页不错位'; Chain = 'G 媒体库可关闭'; Title = '媒体库关闭 → 点「存储」打开的是存储页（页签索引不漂移）'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '7'; PALUNE_SHOT_SETTINGS_WIDTH = '560'; PALUNE_SHOT_SETTINGS_HEIGHT = '470'; PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'G4-关库-入口被拒'; Chain = 'G 媒体库可关闭'; Title = '媒体库关闭 → 触发 openLibrary 只给提示，不弹面板'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = ''; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'G5-开库-对照';     Chain = 'G 媒体库可关闭'; Title = '媒体库开启（对照）→ 设置通用页，开关为开、页签 9 项'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '820'; PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    # H 链：本地播放器的第一屏（主链路 A2/A10）。空态要说清「能怎么打开」，有历史时给「继续上次」。
    @{ Id = 'H1-空态-三入口';   Chain = 'H 主链路·首屏'; Title = '空态第一屏（库开）：打开文件 / 打开文件夹两个按钮 + 拖入提示 + 媒体库、设置两个文字入口'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'H2-空态-续播行';   Chain = 'H 主链路·首屏'; Title = '空态第一屏（库关 + 有最近记录）：出现「继续上次 · 文件名 · 看到 mm:ss」'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; SeedRecent = 'build\qa\p0-media\base.mkv'; SeedResume = '754'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'H3-空态-小窗';     Chain = 'H 主链路·首屏'; Title = '空态第一屏（560 窄窗，库开）：两个按钮 + 两个文字入口不换行、卡片不越界'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Size = '560x470'; SeedRecent = 'build\qa\p0-media\base.mkv'; SeedResume = '754'; Env = @{}; Mode = 'qml'; Wait = 0 }
@{ Id = 'H4-空态-小窗-无记录'; Chain = 'H 主链路·首屏'; Title = '空态第一屏（560 窄窗，库关，无最近记录）：解释句折行后不越界'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Size = '560x470'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    # I 链：专业播放器的两个手感动作（主链路 A8 逐帧/A-B、A9 截图）。
    # A-B 必须在「有文件在播」时才成立，因此全部带 --open 样本播放。
    @{ Id = 'I1-AB循环-进行中'; Chain = 'I 主链路·A8A9'; Title = 'A-B 循环进行中：进度条出现区间带与两个端点，控制条出现「A-B 循环中」'; Theme = 'A'; Panel = ''; Actions = 'seekTo:12,abLoopCycle,seekTo:18,abLoopCycle'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'I2-AB循环-起点已设'; Chain = 'I 主链路·A8A9'; Title = '只设了起点：控制条不出 A-B 按钮，toast 说清「再按一次设终点」'; Theme = 'A'; Panel = ''; Actions = 'seekTo:12,abLoopCycle'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'I3-截图-toast';    Chain = 'I 主链路·A8A9'; Title = '截图：toast 报文件名（片内时间码），文件真的落盘'; Theme = 'A'; Panel = ''; Actions = 'seekTo:12,screenshot'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'I4-截图目录行';    Chain = 'I 主链路·A8A9'; Title = '设置 → 关于页：「截图目录」行带「打开」，未配置时回落家目录'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Env = @{ PALUNE_SETTINGS_PAGE = '8'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    # 逐帧：同一暂停位置连按一次 / 三次，三张图的画面必须互不相同（位置秒数不会变，只能比像素）。
    @{ Id = 'I5-逐帧-一帧';     Chain = 'I 主链路·A8A9'; Title = '暂停后逐帧 +1 再截图：落盘帧 A'; Theme = 'A'; Panel = ''; Actions = 'seekTo:8,playPause,frameStepForward,screenshot'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'I6-逐帧-三帧';     Chain = 'I 主链路·A8A9'; Title = '暂停后逐帧 +3 再截图：落盘帧 B'; Theme = 'A'; Panel = ''; Actions = 'seekTo:8,playPause,frameStepForward,frameStepForward,frameStepForward,screenshot'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    # A1/A10：冷启动的确定态、启动即海报墙、续播提示与「从头播放」出口。
    @{ Id = 'J1-冷启动-确定态';      Chain = 'J 冷启动·续播'; Title = '冷启动首帧前：品牌 + 「正在准备…」确定态（遮罩冻结取证）'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Env = @{ PALUNE_SHOT_HOLD_COVER = '1' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'J2-续播-提示';          Chain = 'J 冷启动·续播'; Title = '打开上次看过的文件：从 00:12 继续并给「从头播放」'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; SeedRecent = $sampleLong; SeedResume = 12; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'J3-续播-从头播放';      Chain = 'J 冷启动·续播'; Title = '点「从头播放」后提示收起、位置回 00:00'; Theme = 'A'; Panel = ''; Actions = 'seekToStart'; Open = $sampleLong; SeedRecent = $sampleLong; SeedResume = 12; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'J4-启动即海报墙';       Chain = 'J 冷启动·续播'; Title = '「启动时显示媒体库」打开：开机直接进媒体库面板'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Env = @{ PALUNE_SHOT_STARTUP_LIBRARY = '1'; PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'J5-启动即海报墙-关库';  Chain = 'J 冷启动·续播'; Title = '媒体库关闭时该开关无效：开机仍是空态，不进面板'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; Env = @{ PALUNE_SHOT_STARTUP_LIBRARY = '1'; PALUNE_SHOT_LIBRARY_STATE = 'off' }; Mode = 'qml'; Wait = 0 }
    # K 链：A4 首帧计时与缓冲提示。慢启动必须真的慢（遮罩冻结取证），
    # 缓冲必须真的在缓冲（限速 HTTP，本地文件读得太快永远出不来 paused-for-cache）。
    @{ Id = 'K1-慢启动-文件名进度'; Chain = 'K 主链路·A4 首帧与缓冲'; Title = '有文件且首帧超过 1.5s：遮罩报出文件名 + 不确定进度条'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_HOLD_COVER = '1'; PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'K2-远程缓冲-百分比';   Chain = 'K 主链路·A4 首帧与缓冲'; Title = '限速远程地址播放中：出现「正在缓冲 N%」，不挡控制条'; Theme = 'A'; Panel = ''; Actions = ''; OpenUrl = '/21-h264-480p-long60s.mp4'; SlowHttp = @{ Port = 8767; Kbps = 25 }; Env = @{ PALUNE_SHOT_DELAY = '3200' }; Mode = 'qml'; Wait = 0 }
    # L 链：A7（章节两态文案）与 A6（字幕样式就地调、改完立刻见到）。
    # A7 的「无章节」态以前压根拍不到——按钮直接隐藏；有章节态则连样本都没有。
    @{ Id = 'L1-无章节-按钮常在';   Chain = 'L 主链路·A6A7'; Title = '无章节文件：控制条仍显示「章节 0」（压暗），不再整个隐藏'; Theme = 'A'; Panel = ''; Actions = 'seekTo:10,playPause'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'L2-无章节-菜单文案';   Chain = 'L 主链路·A6A7'; Title = '无章节文件打开章节菜单：写明「当前文件没有章节」，上一章/下一章禁用'; Theme = 'A'; Panel = ''; Actions = 'seekTo:10,playPause,showTrackMenu:chapters'; Open = $sampleLong; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'L3-有章节-按钮与菜单'; Chain = 'L 主链路·A6A7'; Title = '有章节文件：「章节 3」+ 菜单列出开场/中段/收尾与第 1/3 章'; Theme = 'A'; Panel = ''; Actions = 'seekTo:25,showTrackMenu:chapters'; Open = $sampleChapters; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'L4-字幕菜单-样式行';   Chain = 'L 主链路·A6A7'; Title = '字幕菜单内出现字号/描边/底部位置三个步进器（不改设置窗也能调）'; Theme = 'A'; Panel = ''; Actions = 'seekTo:10,playPause,showTrackMenu:subtitle'; Open = $sampleSubs; Env = @{}; Mode = 'qml'; Wait = 0 }
    # 同一帧、两套样式：字号 15→34、描边 1→3、底部位置 8%→20%，字幕块的像素面积必须变。
    # 应用内抓图看不到 mpv 画面，所以判据落在 mpv 自己写的截图（带字幕）上。
    @{ Id = 'L5-字幕样式-默认';     Chain = 'L 主链路·A6A7'; Title = '默认样式（字号 15 / 描边 1 / 底部 8%）下的字幕'; Theme = 'A'; Panel = ''; Actions = 'playPause,seekTo:10,frameStepForward,screenshot'; Open = $sampleSubs; Env = @{}; Mode = 'qml'; Wait = 0 }
    @{ Id = 'L6-字幕样式-放大';     Chain = 'L 主链路·A6A7'; Title = '字号 34 / 描边 3 / 底部 20% 下的同一个字幕（对照 L5，画面必须变）'; Theme = 'A'; Panel = ''; Actions = 'playPause,seekTo:10,frameStepForward,screenshot'; Open = $sampleSubs; Env = @{ PALUNE_SHOT_SUB_STYLE = '34;3.0;20' }; Mode = 'qml'; Wait = 0 }
    # S 链：迷你窗信息带（1.6.1）。小窗原来只有两条时间码，看不出在放什么。
    # 信息带平时只在「刚进迷你 / 换片 / 鼠标进窗」亮，抓图时鼠标不在窗内，
    # 所以用 PALUNE_SHOT_PIN=mini-info 钉住，才拍得到「它真的报出文件名与队列位置」。
    @{ Id = 'S1-迷你信息条A'; Chain = 'S 迷你窗'; Title = '迷你模式（主题 A）：顶部信息带报出文件名、队列位置与上一集/下一集'; Theme = 'A'; Panel = ''; Actions = 'toggleMiniMode'; Open = $sampleLong; Size = '420x236'; SeedQueue = 'qa\runtime\wide-queue'; Env = @{ PALUNE_SHOT_PIN = 'mini-info' }; Mode = 'qml'; Wait = 0 }
    # T 链：控制条常显 / 自动隐藏（1.6.1）。这条规则此前从来没进过走查，原因很具体：
    # 抓图流程为了让证据"有内容"，抓图前会强制 setChromeVisible(true)，把显隐规则一起盖掉，
    # 于是无论鼠标在不在热区、计时器怎么走，拍出来一律常显（两张对照只差 4 字节）。
    # 所以 T 链必须显式带 PALUNE_SHOT_CHROME=auto 让真实计时器说话，且「钉住 / 不钉」成对出现：
    # 只有一张时，拍到的常显既可能是「悬停生效」也可能是「强制常显」，两种结论无法区分。
    # 抓图点推到进程启动后 10s（播放约 8.5s，越过 2.5s 阈值 3 倍以上），否则计时器还没走完。
    # 三主题各一对：显隐规则是同一份（controlZone + chromeHideTimer），但三套壳层的
    # chrome 组成不同（A 有顶栏 + 两行控制条，B 带技术信息条，C 是单行抽屉式），
    # 「隐藏时整层一起走」在三套壳层里是三次不同的实现，规则一致不等于视觉一致。
    @{ Id = 'T1-控制条-钉住热区'; Chain = 'T 控制条显隐'; Title = '播放中把鼠标钉在控制条热区：控制条与时间码始终在，不排期隐藏'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'T2-控制条-静置隐藏'; Chain = 'T 控制条显隐'; Title = '播放中鼠标不在热区：静置 2.5s 后控制条自己消失，整窗无控件（对照 T1）'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_DELAY = '10000'; PALUNE_SHOT_PIN = 'pointer-away'; PALUNE_SHOT_ALLOW_BLANK = '1' }; Mode = 'qml'; Wait = 0 ; ExpectChromeHidden = $true }
    @{ Id = 'T3-控制条B-钉住热区'; Chain = 'T 控制条显隐'; Title = '主题 B：钉住热区时控制条、技术信息条与顶栏都在'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'T4-控制条B-静置隐藏'; Chain = 'T 控制条显隐'; Title = '主题 B：静置后技术信息条与两层控制条一起消失（A 主题外最容易漏掉的一处）'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_DELAY = '10000'; PALUNE_SHOT_PIN = 'pointer-away'; PALUNE_SHOT_ALLOW_BLANK = '1' }; Mode = 'qml'; Wait = 0 ; ExpectChromeHidden = $true }
    @{ Id = 'T5-控制条C-钉住热区'; Chain = 'T 控制条显隐'; Title = '主题 C：钉住热区时抽屉式控制条与顶栏都在'; Theme = 'C'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'T6-控制条C-静置隐藏'; Chain = 'T 控制条显隐'; Title = '主题 C：静置后整层消失，画面区不留抽屉底板'; Theme = 'C'; Panel = ''; Actions = ''; Open = $sampleLong; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_DELAY = '10000'; PALUNE_SHOT_PIN = 'pointer-away'; PALUNE_SHOT_ALLOW_BLANK = '1' }; Mode = 'qml'; Wait = 0 ; ExpectChromeHidden = $true }
    # Y 链：明暗两套配色（1.7 起）。深色是既有基线，浅色是新增的第二套 Palette。
    # 判据是「同一场景、两套配色各一张」：单拍浅色无法证明「深色没被改坏」，
    # 而「浅色只是把令牌换成深值」这种看起来像通过的错误，只有两张并排才看得出来。
    # 浅色靠场景种子 settings.toml 的 [ui] appearance = "light" 生效（走查器每场景自带配置目录）。
    @{ Id = 'Y1-深色-空态';   Chain = 'Y 明暗主题'; Title = '深色（基线）→ 空态首屏：卡片、强调色、按钮边界'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; SeedSettings = @{ 'ui.appearance' = 'dark' }; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y2-浅色-空态';   Chain = 'Y 明暗主题'; Title = '浅色 → 空态首屏：整窗（含舞台）浅色，窗控三键走界面色，白卡片不再浮在黑窗口上'; Theme = 'A'; Panel = ''; Actions = ''; Open = ''; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y3-浅色-设置通用页'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置通用页（1020）：外观段「明暗」三档行 + 布局卡片分组'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '0'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y4-浅色-播放控制条'; Chain = 'Y 明暗主题'; Title = '浅色 → 播放中钉住控制条：图标（MultiEffect 着色）、时间码、进度空轨在浅底上都能看清'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y5-浅色-媒体库';  Chain = 'Y 明暗主题'; Title = '浅色 → 媒体库侧栏铺开：行/徽标/进度条在浅底上不糊，封面徽标仍走深底板'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light' }; SeedLibrary = 'qa\runtime\samples'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y6-浅色-播放队列'; Chain = 'Y 明暗主题'; Title = '浅色 → 播放队列：行悬停/时长列/文字层级在浅底上成立'; Theme = 'A'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light' }; SeedQueue = 'qa\runtime\wide-queue'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    # 舞台底色这一组：三套布局的「无画面」首屏各一张。A 只有一张浮卡、B 有顶栏与检查器、
    # C 有标题胶囊——三种壳层压在同一块舞台上，只有逐布局各拍一张才能证明「整个窗口都变浅了」。
    @{ Id = 'Y7-深色-播放控制条'; Chain = 'Y 明暗主题'; Title = '深色（基线）→ 播放中钉住控制条：与 Y4 同场景对照，深色观感不得被浅色改动带偏'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'dark' }; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y8-浅色-空态B';  Chain = 'Y 明暗主题'; Title = '浅色 → B 布局空态：顶栏 glass 底板与窗控三键都落在浅舞台上'; Theme = 'B'; Panel = ''; Actions = ''; Open = ''; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y9-浅色-空态C';  Chain = 'Y 明暗主题'; Title = '浅色 → C 布局空态：标题胶囊 + 右上窗控在浅舞台上成立'; Theme = 'C'; Panel = ''; Actions = ''; Open = ''; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    # 浅色第二组：B / C 的「有内容」状态。1.7.0 只拍了 B/C 空态（Y8 / Y9），有文件时
    # 顶栏、技术信息条、抽屉式控制条都压在黑舞台上——那一层用的仍是 float* 固定色，
    # 与「界面面」上的浅色是两套取值，只有真的播起来才看得见它们有没有读清。
    @{ Id = 'Y10-浅色-播放B'; Chain = 'Y 明暗主题'; Title = '浅色 → B 布局播放中：顶栏 glass 压浅舞台、技术信息条与两层控制条在画面上的取色'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y11-浅色-播放C'; Chain = 'Y 明暗主题'; Title = '浅色 → C 布局播放中：抽屉式控制条与标题胶囊压在黑舞台上的取色'; Theme = 'C'; Panel = ''; Actions = ''; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SHOT_CHROME = 'auto'; PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '10000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y12-浅色-媒体库B'; Chain = 'Y 明暗主题'; Title = '浅色 → B 布局打开媒体库（居中模态）：卡片、行选中、封面徽标在浅底上成立'; Theme = 'B'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light'; 'ui.panelDock' = 'squeeze' }; SeedLibrary = 'qa\runtime\lib-40'; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y13-浅色-媒体库C'; Chain = 'Y 明暗主题'; Title = '浅色 → C 布局打开媒体库（抽屉）：抽屉底板、日期分组、末行底部让开控制条'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light'; 'ui.panelDock' = 'float' }; SeedLibrary = 'qa\runtime\lib-40'; Env = @{ PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y14-浅色-队列B'; Chain = 'Y 明暗主题'; Title = '浅色 → B 布局打开播放队列（挤压列）：行底、当前行、时长列在浅底上成立'; Theme = 'B'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light'; 'ui.panelDock' = 'squeeze' }; SeedQueue = 'qa\runtime\wide-queue'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y15-浅色-队列C'; Chain = 'Y 明暗主题'; Title = '浅色 → C 布局打开播放队列（悬浮卡片）：卡片浮在画面上的底板与文字层级'; Theme = 'C'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; SeedSettings = @{ 'ui.appearance' = 'light'; 'ui.panelDock' = 'float' }; SeedQueue = 'qa\runtime\wide-queue'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on' }; Mode = 'qml'; Wait = 0 }
    # 浅色第三组：设置页只拍了通用页（Y3），其余八页仍是零覆盖。选三页最密的：
    # 文件关联（列表 + 徽标多）、字幕（多档下拉 + 数值行）、媒体库（路径行 + 开关）。
    @{ Id = 'Y16-浅色-设置文件关联'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 文件关联页：格式行、徽标、次级按钮在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '1'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y17-浅色-设置字幕'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 字幕页：下拉框、数值行、说明文字在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '3'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y18-浅色-设置媒体库'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 媒体库页：路径行、扫描开关、只读提示在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '6'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    # 浅色第四组：把设置九页补满。Y3 有通用页、Y16–Y18 有文件关联/字幕/媒体库，
    # 剩下五页（播放、音频、快捷键、存储、关于）在浅色下仍是零覆盖——
    # 而这五页恰好是控件最多的一组：数值步进、开关、快捷键表、路径行、版权块。
    @{ Id = 'Y19-浅色-设置播放'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 播放页：数值行、下拉、开关在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '2'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y20-浅色-设置音频'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 音频页：响度段、直通开关、均衡器段在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '4'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y21-浅色-设置快捷键'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 快捷键页：两列表格、键帽描边、禁用行在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '5'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y22-浅色-设置存储'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 存储页：缓存/日志行、危险动作按钮、容量读数在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '7'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'Y23-浅色-设置关于'; Chain = 'Y 明暗主题'; Title = '浅色 → 设置 · 关于页：版本块、链接、截图目录行在浅底上成立'; Theme = 'A'; Panel = 'settings'; Actions = ''; Open = ''; Size = '1020x900'; SeedSettings = @{ 'ui.appearance' = 'light' }; Env = @{ PALUNE_SETTINGS_PAGE = '8'; PALUNE_SHOT_SETTINGS_WIDTH = '1020'; PALUNE_SHOT_SETTINGS_HEIGHT = '900' }; Mode = 'qml'; Wait = 0 }
    # 迷你窗：420×236 独立小窗，深色只在 S1 拍过；浅色下信息带、按钮底板、时间码是另一套取值。
    @{ Id = 'Y24-浅色-迷你窗'; Chain = 'Y 明暗主题'; Title = '浅色 → 迷你模式（420×236）：信息带、三键、时间码与队列位置在浅底上成立'; Theme = 'A'; Panel = ''; Actions = 'toggleMiniMode'; Open = $sampleLong; Size = '420x236'; SeedSettings = @{ 'ui.appearance' = 'light' }; SeedQueue = 'qa\runtime\wide-queue'; Env = @{ PALUNE_SHOT_PIN = 'mini-info' }; Mode = 'qml'; Wait = 0 }
    # C 抽屉窄窗：660 宽时抽屉占 76%（内容仅 453），海报墙列数、关闭键与右上窗控的间距
    # 都是宽窗看不出来的（改前这里 2 列 226×339 的巨块，窗控还是深底板压在白抽屉上）。
    @{ Id = 'Y25-浅色-库C窄窗'; Chain = 'Y 明暗主题'; Title = '浅色 → C 抽屉（660×500）：海报墙列数、关闭键让位、窗控取色'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x500'; SeedSettings = @{ 'ui.appearance' = 'light'; 'ui.panelDock' = 'float' }; SeedLibrary = 'qa\runtime\lib-40'; Env = @{ PALUNE_SHOT_LIBRARY_STATE = 'on'; PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # U 链（矮窗，1.8.0）：窗口高 < bpShort(520) 时三套皮肤都压一档——B 技术条让位、
    # 控制条 52→44；A 双行控制条 86→64 且主动作降到 ctrlH；C 胶囊 62→44、底距 24→12。
    # 每主题拍「560 对照 + 519 矮窗」一对：只有成对才能证明这条规则在 520 上真的切换过，
    # 而不是两张图恰好好看。U7 补 420 高（检查器四项并两行、内容不被裁），
    # U8 补「悬浮卡片不给控制条压住」（卡片高度按 顶栏下沿→控制条上沿 算）。
    @{ Id = 'U1-A-对照560'; Chain = 'U 矮窗'; Title = '主题 A：660×560（高于 520）对照——双行控制条仍是 86 高、进度条独占一行'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x560'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U2-A-矮窗519'; Chain = 'U 矮窗'; Title = '主题 A：660×519（矮窗）——控制条压到 64、主动作降 ctrlH，进度条与走带行都不被裁'; Theme = 'A'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x519'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U3-B-对照560'; Chain = 'U 矮窗'; Title = '主题 B：660×560 对照——顶栏 36 + 技术条 34 + 控制条 52 三层都在'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x560'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U4-B-矮窗519'; Chain = 'U 矮窗'; Title = '主题 B：660×519 矮窗——技术条整条让位、控制条 44，顶栏两枚面板入口仍在'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x519'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U5-C-对照560'; Chain = 'U 矮窗'; Title = '主题 C：660×560 对照——胶囊 62 高、底距 24'; Theme = 'C'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x560'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U6-C-矮窗519'; Chain = 'U 矮窗'; Title = '主题 C：660×519 矮窗——胶囊 44 高、底距 12，四枚动作不互相压'; Theme = 'C'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x519'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U7-B-矮窗420'; Chain = 'U 矮窗'; Title = '主题 B：660×420——检查器四项并两行（时长｜音轨字幕 / 解码｜速度）全在，不出卡片'; Theme = 'B'; Panel = ''; Actions = ''; Open = $sampleLong; Size = '660x420'; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '5000' }; Mode = 'qml'; Wait = 0 }
    @{ Id = 'U8-A-库矮窗519'; Chain = 'U 矮窗'; Title = '主题 A：660×519 + 悬浮媒体库——卡片底在控制条上沿之上，末排海报不被控制条盖住'; Theme = 'A'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x519'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # U9：矮窗最矮一档的 C 抽屉。抽屉是全高的，420 高时「工具行 + 日期分组 + 海报墙」
    # 三段要挤进 420 - 胶囊带，最容易被挤掉的是海报墙本身——它一旦被压到 0 高，
    # 用户看到的是「有分组标题、没有海报」，而面板本身还在，看起来不像坏了。
    @{ Id = 'U9-C-库矮窗420'; Chain = 'U 矮窗'; Title = '主题 C：660×420 + 抽屉媒体库——工具行与日期分组在，海报墙仍有整行可见、不压胶囊'; Theme = 'C'; Panel = ''; Actions = 'openLibrary'; Open = $sampleLong; Size = '660x420'; SeedLibrary = 'qa\runtime\lib-40'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
    # U10：同一高度的队列浮卡。库是通高抽屉、队列是浮卡，两者的下边界各算各的
    # （卡片底 = 窗口高 − 胶囊带 − spaceL），只测其中一个会漏掉另一半。
    @{ Id = 'U10-C-队列矮窗420'; Chain = 'U 矮窗'; Title = '主题 C：660×420 + 队列浮卡——卡片底停在胶囊上沿之上 12px，列表末行按滚动区裁切'; Theme = 'C'; Panel = ''; Actions = 'openQueue'; Open = $sampleLong; Size = '660x420'; SeedQueue = 'qa\runtime\wide-queue'; SeedSettings = @{ 'ui.panelDock' = 'float' }; Env = @{ PALUNE_SHOT_PIN = 'chrome-hover'; PALUNE_SHOT_DELAY = '9000' }; Mode = 'qml'; Wait = 0 }
)

# 覆盖断言（先查「这屏有没有场景」，再谈判据）：对场景表本身做静态检查，与 -Only 无关。
# 起因 2026-12-16：设置 → 通用页压根没有场景，用户小屏截图一眼三处硬伤，走查却报通过。
$settingPages = 0..8   # SettingsPanel 的 9 个页面：通用/文件关联/播放/字幕/音频/快捷键/媒体库/存储/关于
$settingScenarios = $scenarios | Where-Object { $_.Panel -eq 'settings' }
$missingPages = $settingPages | Where-Object {
    $p = $_
    -not ($settingScenarios | Where-Object { $_.Env.PALUNE_SETTINGS_PAGE -eq "$p" })
}
if ($missingPages) {
    throw ("设置页覆盖不足：页号 " + ($missingPages -join ',') + " 没有任何抓图场景。设置类面板必须一页一行场景。")
}
$noNarrow = $settingPages | Where-Object {
    $p = $_
    -not ($settingScenarios | Where-Object {
        $_.Env.PALUNE_SETTINGS_PAGE -eq "$p" -and
        $_.Env.PALUNE_SHOT_SETTINGS_WIDTH -and [int]$_.Env.PALUNE_SHOT_SETTINGS_WIDTH -lt 720
    })
}
if ($noNarrow) {
    throw ("设置页窄窗覆盖不足：页号 " + ($noNarrow -join ',') + " 没有宽度 < 720 的场景。小屏压窄窗口是独立工况。")
}
# 可滚页必须有「先滚到底再切页」的场景，否则换页是否回顶永远查不出来
$scrollPages = @('0', '1', '6', '7')   # 通用 / 文件关联 / 媒体库 / 存储：内容高于窗口
$noScroll = $scrollPages | Where-Object {
    $p = $_
    -not ($settingScenarios | Where-Object {
        $_.Env.PALUNE_SETTINGS_PAGE -eq "$p" -and $_.Env.PALUNE_SHOT_SETTINGS_SCROLL
    })
}
if ($noScroll) {
    throw ("可滚设置页缺少「滚后切页」场景：页号 " + ($noScroll -join ',') + "。")
}

# G 链断言：媒体库关闭是产品默认形态（新装即关）。没有任何关库场景 = 用户最常看到的
# 那台机器没人查过。三类缺一不可：关库页面、关库下的页号映射、关库下的入口被拒。
$libOff = $scenarios | Where-Object { $_.Env.PALUNE_SHOT_LIBRARY_STATE -eq 'off' }
if (-not $libOff) {
    throw "缺少「媒体库关闭」形态的场景（G 链）：关掉媒体库后的界面没有任何覆盖。"
}
if (-not ($libOff | Where-Object { $_.Env.PALUNE_SETTINGS_PAGE -eq '7' })) {
    throw "缺少「媒体库关闭 + 存储页（页号 7）」场景：页签少一项后页号是否偏移查不出来。"
}
if (-not ($libOff | Where-Object { $_.Actions -match 'openLibrary' })) {
    throw "缺少「媒体库关闭 + 触发 openLibrary」场景：入口被拒时的提示没人查。"
}
# 入口清单断言：每个出现 openLibrary 的 QML 文件，同文件必须有 libraryEnabled 门控。
# 起因 2026-12-16：空态卡的「媒体库」按钮是第 4 个入口，前三处都加了门控、它漏了，
# 抓图里一眼能看见，纯靠人记「一共几处入口」迟早再漏。
$qmlRoot = Join-Path $RepoRoot 'qml'
$openLibraryFiles = Get-ChildItem -Path $qmlRoot -Recurse -Filter *.qml |
    Select-String -Pattern 'openLibrary' | Select-Object -ExpandProperty Path -Unique
foreach ($f in $openLibraryFiles) {
    $text = [IO.File]::ReadAllText($f)
    if ($text -notmatch 'libraryEnabled') {
        throw ("媒体库入口没有开关门控：" + $f + "（关掉媒体库后这里仍能点进库）")
    }
}

# H 链断言：空态是「关掉媒体库之后」的唯一第一屏（主链路 A2/A10），必须同时覆盖
# 「干净空态」「有最近记录（继续上次）」「窄窗不破版」三种形态，缺一项直接抛错。
$idleScenes = $scenarios | Where-Object { $_.Chain -match 'H 主链路' }
if (-not $idleScenes) {
    throw "缺少「空态第一屏」场景（H 链）：纯本地播放器最常看到的一屏没有任何覆盖。"
}
if (-not ($idleScenes | Where-Object { $_.SeedRecent })) {
    throw "缺少「空态 + 有最近记录」场景：「继续上次」这一行永远不会出现在证据里。"
}
if (-not ($idleScenes | Where-Object { $_.Size -match '^560' })) {
    throw "缺少「空态 + 560 窄窗」场景：两个按钮与两个文字入口挤在一行会不会越界查不出来。"
}
# UI-11：空态那句「为什么这里空着」的解释句只在「没有最近记录」时出现，窄窗下会折行，
# 两种形态都要有图；同时锁住它的可见条件，防止以后被改成无条件常显（那时它会和续播行抢位置）。
if (-not ($idleScenes | Where-Object { $_.Size -match '^560' -and -not $_.SeedRecent })) {
    throw "缺少「空态 + 560 窄窗 + 无最近记录」场景：解释句折行后的排版没有任何覆盖。"
}
$emptyStateQml = Get-Content -LiteralPath (Join-Path $RepoRoot 'qml\components\EmptyState.qml') -Raw
# 断言的对象随 3.7（H3）换过：那句解释句的可见条件从「有没有 lastPlayed」改成
# 「最近播放列表是否为空」（`visible: empty.recent.length === 0`）。旧断言一直红在这里，
# 走查因此在预检处就死掉、整轮拍不到任何图——判据必须钉在当前真身上。
if ($emptyStateQml -notmatch 'visible:\s*empty\.recent\.length === 0') {
    throw "EmptyState.qml 的解释句必须绑定 visible: empty.recent.length === 0（有记录时让位给最近播放列表）。"
}

# I 链断言：A8（逐帧 / A-B）与 A9（截图）必须各有「有文件在播」的场景。
# 起因 2026-12-16：A-B 循环与截图都已经能用，但走查里没有任何一屏拍过它们，
# 结果「功能存在」和「界面能看见」被混为一谈。
$proScenes = $scenarios | Where-Object { $_.Chain -match 'I 主链路' }
if (-not $proScenes) {
    throw "缺少「专业手感动作」场景（I 链）：逐帧 / A-B / 截图没有任何覆盖。"
}
if (-not ($proScenes | Where-Object { $_.Actions -match 'abLoopCycle' })) {
    throw "缺少「A-B 循环」场景：循环区间与状态按钮永远不会出现在证据里。"
}
if (-not ($proScenes | Where-Object { $_.Actions -match 'screenshot' -and $_.Open })) {
    throw "缺少「播放中截图」场景：截图是必须真有文件在播才能验的动作。"
}
if (-not ($proScenes | Where-Object { $_.Actions -match 'seekTo:12,abLoopCycle$' })) {
    throw "缺少「只设起点」场景：三段式第一步的提示没人查，设完 B 之后的行为就算对了也不算数。"
}

# J 链断言：A1（首帧前确定态 / 启动即海报墙）与 A10（续播提示 + 撤销出口）必须各有场景。
# 起因 2026-12-16：A8/A9 已经「实现完但没人拍过」，同一个错误不要在 A1/A10 上重犯。
$coldScenes = $scenarios | Where-Object { $_.Chain -match 'J 冷启动' }
if (-not $coldScenes) {
    throw "缺少「冷启动与续播」场景（J 链）：A1/A10 的行为没有任何覆盖。"
}
if (-not ($coldScenes | Where-Object { $_.Env.PALUNE_SHOT_HOLD_COVER })) {
    throw "缺少「首帧前确定态」场景：启动遮罩上到底写了什么没人查。"
}
if (-not ($coldScenes | Where-Object { $_.SeedResume -and $_.Actions -notmatch 'seekToStart' })) {
    throw "缺少「续播提示」场景：从上次位置继续时没有任何提示。"
}
if (-not ($coldScenes | Where-Object { $_.SeedResume -and $_.Actions -match 'seekToStart' })) {
    throw "缺少「续播后从头播放」场景：提示给了，撤销出口没人查。"
}
if (-not ($coldScenes | Where-Object { $_.Env.PALUNE_SHOT_STARTUP_LIBRARY -eq '1' -and $_.Env.PALUNE_SHOT_LIBRARY_STATE -eq 'on' })) {
    throw "缺少「启动即海报墙」场景：开关是否真的生效没查。"
}
if (-not ($coldScenes | Where-Object { $_.Env.PALUNE_SHOT_STARTUP_LIBRARY -eq '1' -and $_.Env.PALUNE_SHOT_LIBRARY_STATE -eq 'off' })) {
    throw "缺少「媒体库关闭时该开关无效」反证场景：门控有没有漏就看这一条。"
}

# K 链断言：A4 的两种「等」必须各有一张真图——首帧慢（有文件名 + 进度）与远程缓冲（真的在缓冲）。
# 起因 2026-12-16：首帧计时改造完成但没有一屏拍到「慢的时候界面写了什么」，
# 只看日志数字不足以说明用户当时看到的是什么。
$waitScenes = $scenarios | Where-Object { $_.Chain -match 'K 主链路' }
if (-not $waitScenes) {
    throw "缺少「首帧与缓冲」场景（K 链）：慢启动与缓冲提示没有任何覆盖。"
}
if (-not ($waitScenes | Where-Object { $_.Env.PALUNE_SHOT_HOLD_COVER -and $_.Open })) {
    throw "缺少「慢启动 + 有文件」场景：遮罩上有没有报文件名查不出来。"
}
if (-not ($waitScenes | Where-Object { $_.SlowHttp })) {
    throw "缺少「远程缓冲」场景：本地样本读得太快，paused-for-cache 永远不会触发，「正在缓冲」提示等于没人验过。"
}

# L 链断言：A7 的章节两态、A6 的样式即时生效都必须有真图。
# 起因 2026-12-16：章节按钮在无章节时直接隐藏，走查里从来没有「有章节」的样本，
# 于是「按钮消失了」这件事靠肉眼才发现；字幕样式同理，只拍设置页拍不出画面变化。
$trackScenes = $scenarios | Where-Object { $_.Chain -match 'L 主链路' }
if (-not $trackScenes) {
    throw "缺少「章节两态 / 字幕样式」场景（L 链）：A6/A7 没有任何覆盖。"
}
if (-not ($trackScenes | Where-Object { $_.Open -match '22-chapters' })) {
    throw "缺少「有章节」场景：没有带章节的样本，章节列表与「第 N/M 章」永远拍不到（先跑 tools/qa/gen_samples.py）。"
}
if (-not ($trackScenes | Where-Object { $_.Open -match '21-h264-480p-long60s' -and $_.Actions -match 'showTrackMenu:chapters' })) {
    throw "缺少「无章节 + 打开章节菜单」场景：按钮压暗了但点开写什么没人查。"
}
$styleScenes = @($trackScenes | Where-Object { $_.Open -match '23-subs' -and $_.Actions -match 'screenshot' })
if (@($styleScenes | Where-Object { $_.Env.PALUNE_SHOT_SUB_STYLE }).Count -eq 0 -or
    @($styleScenes | Where-Object { -not $_.Env.PALUNE_SHOT_SUB_STYLE }).Count -eq 0) {
    throw "缺少「字幕样式对照」场景：必须同一帧、两套样式各截一张（带字幕的 mpv 截图），否则「改了样式画面有没有变」无从判断。"
}
# T 链断言：控制条「悬停不隐藏 / 静置隐藏」必须有成对场景，且两张都必须关掉抓图前的强制常显。
# 起因 2026-12-20：这两个状态只能靠鼠标进入，走查里一次都没拍过；而抓图流程自带
# 「拍图前 setChromeVisible(true)」，不关掉它，钉不钉、等多久都拍成同一张常显图
# （实测两张对照只差 4 字节），等于这条规则永远无法被证伪。
$chromeScenes = @($scenarios | Where-Object { $_.Chain -match 'T 控制条显隐' })
if ($chromeScenes.Count -eq 0) {
    throw "缺少「控制条显隐」场景（T 链）：悬停不隐藏与静置隐藏两个状态没有任何覆盖。"
}
$chromeAuto = @($chromeScenes | Where-Object { $_.Env.PALUNE_SHOT_CHROME -eq 'auto' })
if ($chromeAuto.Count -lt 2) {
    throw "控制条显隐场景不足两张（需成对：一张钉住热区、一张不钉）：只有一张时，拍到的常显既可能是悬停生效也可能是强制常显，两种结论无法区分。"
}
# 逐主题成对：A / B / C 三套壳层的 chrome 组成不同（B 多一条技术信息条、C 是抽屉式单行），
# 「隐藏时整层一起走」是三次独立实现，只测 A 等于默认另外两个皮肤没事。
foreach ($theme in @('A', 'B', 'C')) {
    $pair = @($chromeAuto | Where-Object { $_.Theme -eq $theme })
    if (-not ($pair | Where-Object { $_.Env.PALUNE_SHOT_PIN -match 'chrome-hover' })) {
        throw ("主题 {0} 缺少「钉住控制条热区」场景：悬停不隐藏这一半没有覆盖。" -f $theme)
    }
    # 对照的一半不能钉 chrome-hover；4.8.1 起它可以钉 pointer-away（把「指针在不在窗内」钉成不在），
    # 否则本机窗口铺满屏幕、真实指针必然在热区里，静置隐藏永远拍不到。
    if (-not ($pair | Where-Object { $_.Env.PALUNE_SHOT_PIN -notmatch 'chrome-hover' })) {
        throw ("主题 {0} 缺少「不钉 chrome-hover」的对照场景：没有它，钉住那张永远无法说明规则真的跑过。" -f $theme)
    }
}
if (-not ($chromeAuto | Where-Object { [int]$_.Env.PALUNE_SHOT_DELAY -ge 2500 })) {
    throw "控制条显隐场景的抓图点早于隐藏阈值 2500ms：计时器还没走完就拍了，两张必然一样。"
}
# 静态锁：抓图路径里的强制常显必须挂在 forceChrome 开关上。谁把它改回无条件执行，
# 上面两张图会重新变成「一模一样」，而图本身不会报错——所以这条断言要在跑之前先拦。
$appCppPath = Join-Path $RepoRoot 'src\app\AppController.cpp'
$appCpp = [IO.File]::ReadAllText($appCppPath)
if ($appCpp -notmatch 'PALUNE_SHOT_CHROME' -or $appCpp -notmatch 'forceChrome') {
    throw "AppController 抓图前的 setChromeVisible(true) 丢了 PALUNE_SHOT_CHROME=auto 开关：控制条显隐从此拍不出来（T 链两张图会退化成同一张常显图）。"
}

# U 链断言（矮窗，1.8.0）：三套皮肤各要有一对「≥520 的对照」与「<520 的矮窗」。
# 只有半张图时「压一档」被改回去也查不出来——两张尺寸相同、都好看，正是要拦的形态。
$shortScenes = @($scenarios | Where-Object { $_.Chain -match 'U 矮窗' })
if (-not $shortScenes) {
    throw "缺少「矮窗形态」场景（U 链）：窗口高 < 520 时的 chrome 压档没有任何覆盖。"
}
foreach ($theme in @('A', 'B', 'C')) {
    $pair = @($shortScenes | Where-Object { $_.Theme -eq $theme })
    $hasTall = @($pair | Where-Object { $_.Size -and [int](($_.Size -split 'x')[1]) -ge 520 })
    $hasShort = @($pair | Where-Object { $_.Size -and [int](($_.Size -split 'x')[1]) -lt 520 })
    if (-not $hasTall) {
        throw ("主题 {0} 缺少「非矮窗对照」场景（U 链）：没有它，矮窗那张无法说明规则真的切换过。" -f $theme)
    }
    if (-not $hasShort) {
        throw ("主题 {0} 缺少「矮窗」场景（U 链）：窗口压到 520 以下没有覆盖。" -f $theme)
    }
}
# 静态锁：矮窗里必须有一格「C 抽屉 + 最矮一档（≤440）」。C 的抽屉是全高的，
# 它的内容底只靠 capsuleBandAt 收——那一行改回 space3XL 时，420 高下海报墙会被
# 压到只剩标题、且胶囊盖住最后一行；两件事都不会让面板消失，所以看起来「没坏」。
$drawerShortest = @($shortScenes | Where-Object {
    $_.Theme -eq 'C' -and $_.Actions -match 'openLibrary' -and $_.Size -and [int](($_.Size -split 'x')[1]) -le 440
})
if (-not $drawerShortest) {
    throw "缺少「主题 C + 抽屉媒体库 + 窗口高 ≤440」场景（U9）：抽屉内容有没有让开胶囊拍不出来。"
}
# 静态锁：同一高度还要有队列浮卡（U10）。库是通高抽屉、队列是浮卡，下边界分开算；
# 只锁抽屉的话，队列 card 把胶囊让位算错（多留或少留）都拍不出来。
$queueShortest = @($shortScenes | Where-Object {
    $_.Theme -eq 'C' -and $_.Actions -match 'openQueue' -and $_.Size -and [int](($_.Size -split 'x')[1]) -le 440
})
if (-not $queueShortest) {
    throw "缺少「主题 C + 队列浮卡 + 窗口高 ≤440」场景（U10）：队列卡底与控制条胶囊的间距拍不出来。"
}
# 静态锁：矮窗判定必须走 tokens.bpShort，不能退回裸数字（D6）。三套布局各查一次。
foreach ($layout in @('LayoutA', 'LayoutB', 'LayoutC')) {
    $layoutPath = Join-Path $qmlRoot ("layouts\{0}\{0}.qml" -f $layout)
    if (-not (Test-Path -LiteralPath $layoutPath)) {
        throw ("找不到布局文件：" + $layoutPath)
    }
    $layoutText = [IO.File]::ReadAllText($layoutPath)
    if ($layoutText -notmatch 'tokens\.bpShort') {
        throw ("{0} 的矮窗判定没有走 tokens.bpShort：裸数字阈值与令牌各存一份，改一处忘一处。" -f $layout)
    }
}
# 静态锁：B 的技术条必须在矮窗让位（矮窗里它只吃 34px 高度、不承担任何操作）。
$layoutBText = [IO.File]::ReadAllText((Join-Path $qmlRoot 'layouts\LayoutB\LayoutB.qml'))
if ($layoutBText -notmatch 'techBarHeight:\s*layoutB\.denseChrome\s*\?\s*0') {
    throw "LayoutB 的技术条没有在矮窗（denseChrome）让位：660×500 下 chrome 会回到 122px。"
}

# 覆盖断言全部针对场景表本身（与 -Only 无关），所以过滤放在这些断言之后。
# 让位方式断言（D 链）：B/C 各要有一对「挤压 / 悬浮」。
# 起因 2026-12-20：`[ui] panelDock` 只有 A 的队列会真挤压，B/C 上画面让了列宽、面板却还浮着，
# 右缘留一条空带；而两档各自都「看起来正常」，谁都没拍过 B/C 的挤压。现在队列三主题都能成列，
# 所以每主题必须同时有挤压与悬浮两张，缺一半就说明又有人把判定抄漏了。
foreach ($theme in @('B', 'C')) {
    $dockScenes = @($scenarios | Where-Object { $_.Theme -eq $theme -and $_.Actions -match 'openQueue' })
    if (-not ($dockScenes | Where-Object { $_.SeedSettings -and $_.SeedSettings['ui.panelDock'] -eq 'squeeze' })) {
        throw ("主题 {0} 缺少「队列挤压」场景：宽度让位这一半没有覆盖。" -f $theme)
    }
    if (-not ($dockScenes | Where-Object { $_.SeedSettings -and $_.SeedSettings['ui.panelDock'] -eq 'float' })) {
        throw ("主题 {0} 缺少「队列悬浮」场景：没有对照，挤压那张无法说明画面真的让了宽。" -f $theme)
    }
}
# 媒体库的让位断言：A 要有一对（库在 A 是右侧常驻列，两档都成立），B/C 各要有一张
# 「选了挤压」的图作为「按设计不让位」的旁证。缺 A 的两档 = 库的让位没人查；
# 缺 B/C 的挤压图 = 以后有人把「库在 B/C 不平移」当缺陷改回去时没有任何反证。
$libScenes = @($scenarios | Where-Object { $_.Actions -match 'openLibrary' })
foreach ($mode in @('squeeze', 'float')) {
    if (-not ($libScenes | Where-Object { $_.Theme -eq 'A' -and $_.SeedSettings -and $_.SeedSettings['ui.panelDock'] -eq $mode })) {
        throw ("主题 A 缺少「媒体库 {0}」场景：库是 A 唯一成列的侧栏，这一档没有覆盖。" -f $mode)
    }
}
foreach ($theme in @('B', 'C')) {
    if (-not ($libScenes | Where-Object { $_.Theme -eq $theme -and $_.SeedSettings -and $_.SeedSettings['ui.panelDock'] -eq 'squeeze' })) {
        throw ("主题 {0} 缺少「选了挤压仍打开媒体库」的场景：无法证明库在该主题按设计不让位。" -f $theme)
    }
}
# C 的抽屉还要成对（挤压 + 悬浮）：两档在 C 上都不改抽屉宽度，差的是「抽屉内容有没有
# 让开底部胶囊」——只留一张，那条底内距改成 0 也照样过。
if (-not ($libScenes | Where-Object { $_.Theme -eq 'C' -and $_.SeedSettings -and $_.SeedSettings['ui.panelDock'] -eq 'float' })) {
    throw "主题 C 缺少「媒体库悬浮档」场景：抽屉内容让开控制条胶囊的效果没有任何覆盖。"
}
# 静态锁：C 抽屉的底内距必须从 Tokens.capsuleBandAt 派生。写回常量（或干脆删掉）时，
# D10/D11 两张图肉眼差别只有底部一行，最容易「看着没坏」就过去了。
# 静态锁（4.8.0 起口径变了）：媒体库打开时底部胶囊不再显示，抽屉不需要为它留让位带，
# 三形态统一收底——底内距必须与左右同一套（`anchors.bottomMargin: anchors.leftMargin`）。
# 有人把这行改回 `capsuleBandAt(...)` 或硬编码常量，说明「胶囊让位」那套又回来了，
# D10/D11 必须重拍。旧断言钉的是 capsuleBandAt，代码已经不走它，判据跟着真身走。
$libQmlPath = Join-Path $RepoRoot 'qml\LibraryPanel.qml'
$libQml = [IO.File]::ReadAllText($libQmlPath)
if ($libQml -notmatch 'anchors\.bottomMargin:\s*anchors\.leftMargin') {
    throw "LibraryPanel 的抽屉底内距不再与左右同一套（anchors.bottomMargin: anchors.leftMargin）：要么胶囊让位带回来了，要么收底被改成常量。"
}
# 列表视图也要覆盖：海报墙被压住是「少了半张卡」，列表被压住是「末行读不全 + 行底线被截」，
# 两种观感不同；`library.viewMode` 是持久化项，只拍海报墙等于默认列表视图没人看过。
foreach ($mode in @('squeeze', 'float')) {
    if (-not ($libScenes | Where-Object {
                $_.Theme -eq 'C' -and $_.SeedSettings -and
                $_.SeedSettings['ui.panelDock'] -eq $mode -and $_.SeedSettings['library.viewMode'] -eq 'list' })) {
        throw ("主题 C 缺少「列表视图 + {0} 档」的媒体库场景：列表末行被胶囊截断这件事没有任何覆盖。" -f $mode)
    }
}
if ($Only) {
    $all = @($scenarios).Count
    $scenarios = $scenarios | Where-Object { $_.Id -match $Only -or $_.Chain -match $Only }
    # 过滤后一个都没剩必须炸：`-Only` 是正则（对 id / 链名 -match），写 `"A1-,N1-"` 这种逗号串
    # 一个都不匹配，脚本照样走完、照样 exit 0 —— 读的人只会看到「完成：0 个场景」并且当成通过。
    if (@($scenarios).Count -eq 0) {
        throw ("-Only '{0}' 一个场景都没匹配（共 {1} 个场景）。它是正则，多场景请写交替，如 -Only ""^(A1|N1)-""" -f $Only, $all)
    }
}
# OutDir 必须是绝对路径：Start-Process 的 WorkingDirectory 是 exe 目录，
# 相对路径会被应用按自己的 CWD 解析，截图就写进了 build\Release\docs\... 而脚本永远等不到文件。
$OutDir = [IO.Path]::GetFullPath($OutDir, (Get-Location).Path)
if (-not (Test-Path -LiteralPath $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }

$results = @()
# 判据红项先收集、报告先落盘，最后统一 exit —— 一条判据红了不许把整轮证据带走。
# 2026-12-28 起因：A1 冷启动超阈在写 results.json 之前 throw，148 个场景、141 张图只剩 PNG，
# 没有一行判定记录：红在哪、其余 147 个场景什么结果，全都无从复核。
$script:Reds = New-Object System.Collections.Generic.List[string]
function Add-Red {
    param([string]$Id, [string]$Why)
    $script:Reds.Add(('{0}：{1}' -f $Id, $Why)) | Out-Null
    Write-Host ("[红] {0}：{1}" -f $Id, $Why)
}

# 冷启动判据的基准按机器定，不拿开发机的绝对毫秒当门槛：
# 2026-12-28 这台验证机上 qtReady→qmlLoaded 稳定约 1.9s（丢弃式预热前后几乎一样 → 是 QML 树加载成本，
# 不是磁盘冷读，冷读假说被实测否掉），interactive 恒在 2.1–2.5s。1500ms 是开发机 200%DPI 上标的
# 1277+18%，换机器就必红，红了也不说明产品变慢 —— 它测的成了「哪台机器」。
# 改法：本机基线 + 回归容许度，另加 4000ms 绝对天花板管「能不能开」；无基线的新机器只判天花板不红。
$baselinePath = Join-Path $RepoRoot 'tools\qa\baselines\startup.json'
$machineKey = ('{0}|{1}x{2}' -f $env:COMPUTERNAME, $ShotWidth, $ShotHeight)
$startupBaseline = $null
if (Test-Path -LiteralPath $baselinePath) {
    $blob0 = Get-Content -LiteralPath $baselinePath -Raw -Encoding UTF8 | ConvertFrom-Json
    $hit0 = @($blob0.machines | Where-Object { $_.key -eq $machineKey })
    if ($hit0.Count -gt 0) { $startupBaseline = $hit0[0] }
}
if ($startupBaseline) {
    $limPre = [int]($startupBaseline.interactiveMs * (1 + $startupBaseline.tolerancePct / 100) + $startupBaseline.toleranceMs)
    Write-Host ("冷启动基线（{0}）：interactive {1}ms，红阈 {2}ms（+{3}% +{4}ms）" -f $machineKey, $startupBaseline.interactiveMs, $limPre, $startupBaseline.tolerancePct, $startupBaseline.toleranceMs)
} else {
    Write-Host ("[WARN] 本机无冷启动基线（key={0}）：本轮只判 4000ms 天花板；要判回归先跑 -UpdateStartupBaseline" -f $machineKey)
}
foreach ($s in $scenarios) {
    Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
    # 杀完要等它真的消失再起下一个：Stop-Process 返回时进程可能还在退出，
    # 新实例抢到同名互斥/配置锁后不再开窗，抓图点永远等不到 → 场景被判「未拿到截图」
    # （2026-12-20 实测表现为耗时正好撞 20s 上限、stderr 全空、进程仍活着）。
    $killDeadline = (Get-Date).AddSeconds(8)
    while ((Get-Process -Name Palune -ErrorAction SilentlyContinue) -and (Get-Date) -lt $killDeadline) {
        Start-Sleep -Milliseconds 150
    }
    Start-Sleep -Milliseconds 400

    $png = Join-Path $OutDir ($s.Id + '.png')
    if (Test-Path -LiteralPath $png) { [IO.File]::Delete($png) }   # 永久删除，不进回收站
    $stdout = Join-Path $OutDir ($s.Id + '.out.txt')
    $stderr = Join-Path $OutDir ($s.Id + '.err.txt')

    # Start-Process 用空格拼接参数，含空格的路径必须显式加引号，
    # 否则会被拆成多个参数（本机路径含 "Tyler Zhang"，曾因此全部抓图静默失败）。
    $q = { param($v) if ($v -match '\s') { '"' + $v + '"' } else { $v } }
    $argList = @()
    if ($s.Theme) { $argList += @('--ui-theme', (& $q $s.Theme)) }
    if ($s.Panel) { $argList += @('--ui-panel', (& $q $s.Panel)) }
    if ($s.Actions) { $argList += @('--ui-actions', (& $q $s.Actions)) }
    if ($s.Open) {
        # 样本必须真实存在且是绝对路径：路径写错时应用只是「打不开文件」，
        # 而场景会把它记成「产品截图失败/首帧不来」，红得毫无指向性。
        if (-not [IO.Path]::IsPathRooted($s.Open)) { throw "场景 $($s.Id) 的媒体路径必须是绝对路径：$($s.Open)" }
        if (-not (Test-Path -LiteralPath $s.Open)) { throw "场景 $($s.Id) 的媒体不存在：$($s.Open)" }
        $argList += @('--open', (& $q $s.Open))
    }
    # 慢速 HTTP 场景：起一个限速服务，用「裸位置参数」传 URL（--open 只认本地路径）。
    $slowSrv = $null
    if ($s.SlowHttp) {
        if (-not $PyExe) { throw "缺少 python，无法启动限速 HTTP 服务（工具 tools/qa/slow_http.py）" }
        $slowPort = [int]$s.SlowHttp.Port
        $slowSrv = Start-Process -FilePath $PyExe -PassThru -WindowStyle Hidden `
            -WorkingDirectory $RepoRoot -ArgumentList (@($PyLead) + @(
                (& $q (Join-Path $RepoRoot 'tools\qa\slow_http.py')),
                '--root', (& $q (Join-Path $RepoRoot 'qa\runtime\samples')),
                '--port', "$slowPort", '--kbps', "$($s.SlowHttp.Kbps)"))
        Start-Sleep -Milliseconds 1200
        # 服务器没起来就别装了：直接抛错，否则抓到的会是一张「播放失败」，
        # 看着像缓冲提示没做对，其实是被测对象压根没被打开。
        try {
            $probe = Invoke-WebRequest -Uri ('http://127.0.0.1:' + $slowPort + $s.OpenUrl) -Method Head -TimeoutSec 5
            if ($probe.StatusCode -ne 200) { throw "HTTP $($probe.StatusCode)" }
        } catch {
            throw ("限速 HTTP 服务没起来（端口 " + $slowPort + "）：" + $_.Exception.Message)
        }
        $argList += ('http://127.0.0.1:' + $slowPort + $s.OpenUrl)
    }
    # 固定抓图窗口尺寸：靠窗口记忆会随上次运行/DPI 变化，同一批证据尺寸不一致就无法精读比对。
    if ($s.Mode -eq 'qml') { $argList += @('--ui-size', (& $q $(if ($s.Size) { $s.Size } else { "$ShotWidth`x$ShotHeight" }))) }
    if ($s.Mode -eq 'qml') { $argList += @('--ui-capture', (& $q $png)) }

    $startParams = @{
        FilePath = $Exe; ArgumentList = $argList
        WorkingDirectory = (Split-Path $Exe -Parent)
        PassThru = $true
        RedirectStandardOutput = $stdout; RedirectStandardError = $stderr
    }
    # 每个场景一个独立配置目录：同一次运行内场景之间不再串状态。
    # 2026-12-17 起因：H3 种了「继续上次」之后，本该没有最近记录的 H4 仍带着那条记录——
    # 「无记录的空态」只有排在第一个场景时才成立，判据拍到的其实是上个场景的残留。
    $sceneCfg = Join-Path $ConfigDir ($s.Id -replace '[\\/:*?"<>|]', '_')
    if (Test-Path -LiteralPath $sceneCfg) { [IO.Directory]::Delete($sceneCfg, $true) }
    New-Item -ItemType Directory -Force -Path $sceneCfg | Out-Null
    # 设置项种子：把「非默认值」先写进本场景自己的 settings.toml，用来拍「已选中/已开启」态。
    # 抓图只有一帧，靠脚本点界面留不住点选后的状态，所以持久化值才是指标。
    # 例：SeedSettings = @{ 'audio.eq' = 'vocal' }（键必须是 section.key）。
    if ($s.SeedSettings) {
        $groups = [ordered]@{}
        foreach ($k in $s.SeedSettings.Keys) {
            $parts = ([string]$k).Split('.', 2)
            if ($parts.Count -ne 2 -or -not $parts[0] -or -not $parts[1]) { throw "SeedSettings 键必须是 section.key：$k" }
            if (-not $groups.Contains($parts[0])) { $groups[$parts[0]] = @() }
            $groups[$parts[0]] += ('{0} = "{1}"' -f $parts[1], $s.SeedSettings[$k])
        }
        $toml = New-Object System.Collections.Generic.List[string]
        $toml.Add('# Palune 配置文件（M1 起格式冻结，未知键会保留）')
        foreach ($g in $groups.Keys) { $toml.Add("[$g]"); foreach ($l in $groups[$g]) { $toml.Add($l) } }
        [IO.File]::WriteAllText((Join-Path $sceneCfg 'settings.toml'), (($toml -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))
    }
    # 观看历史：队列里的时长列只对「播过的条目」有值，而每个场景都用全新隔离配置目录，
    # 天然一条历史都没有 —— 时长列等于永远拍不到。SeedHistory 按「文件（相对仓库根）= 已看秒, 总时长秒」
    # 种进本场景的 watch-history.json，格式与应用自己写的一致（version/records[path,seconds,duration,finished,updated]）。
    if ($s.SeedHistory) {
        $rows = @()
        $stamp = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        foreach ($k in $s.SeedHistory.Keys) {
            $pair = $s.SeedHistory[$k]
            $rows += [ordered]@{
                # 键必须与应用一致：绝对路径 + 正斜杠（WatchHistory::normalizeKey 的归一化结果）。
                # 写成反斜杠会查不到 —— 2026-12-20 实测：历史里有记录，队列里时长列还是空的。
                path = ([IO.Path]::GetFullPath($k, $RepoRoot)).Replace('\', '/')
                seconds = [double]$pair[0]; duration = [double]$pair[1]
                finished = $false; updated = $stamp
            }
        }
        $hist = [ordered]@{ version = 1; records = $rows }
        [IO.File]::WriteAllText((Join-Path $sceneCfg 'watch-history.json'),
            ($hist | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding($false)))
    }
    # 每个场景都带上隔离配置目录，与场景自带的变量合并（后者可覆盖）。
    # 媒体库默认按「开启」跑：A/B/C/E/F 各链的取证对象就是库存在时的界面，
    # 全新安装默认关闭这件事由 G 链显式覆盖（'off'），两边不能混。
    $runEnv = @{ PALUNE_CONFIG_DIR = $sceneCfg; PALUNE_SHOT_LIBRARY_STATE = 'on' }
    # 一律自己杀进程，不让应用自己退（PALUNE_SHOT_KEEP=1）。原因是一个真实竞态：
    # 应用在起抓图通道时按「抓图延迟 + 700ms」排了个自退定时器，而抓图本身要先等启动底色淡出
    # （最多 6000ms）再等遮罩 exposed（最多 5000ms）。机器一慢，自退定时器先到 → 窗口开始收，
    # 抓图这时才去 grabWindow，拿到的全透明 → 应用按「遮罩窗口没有渲染出任何内容」exit 3、不存图。
    # 2026-12-28 实测：D24 与 I3 单跑都复现，日志里「抓图完成，退出进程」比「截图失败」早 8 秒。
    # 脚本本来就会在拿到图之后 Stop-Process（见下方 $proc.HasExited 分支），所以关掉自退没有副作用；
    # 抓图失败那条 exit 3 不受 KEEP 影响，KnownGap 判定照旧。
    if (-not $runEnv.ContainsKey('PALUNE_SHOT_KEEP')) { $runEnv['PALUNE_SHOT_KEEP'] = '1' }
    foreach ($k in $s.Env.Keys) { $runEnv[$k] = $s.Env[$k] }
    # 空态「继续上次」只在有最近记录时出现：给场景种一条（路径;续播秒）。
    if ($s.SeedRecent) {
        $seedPath = [IO.Path]::GetFullPath($s.SeedRecent, $RepoRoot)
        $runEnv['PALUNE_SHOT_SEED_RECENT'] = $seedPath + ';' + $s.SeedResume
    }
    # 队列长列表：把夹具目录整个交给客户端递归铺队列（相对路径按仓库根解析）。
    if ($s.SeedQueue) {
        $runEnv['PALUNE_SHOT_SEED_QUEUE'] = [IO.Path]::GetFullPath($s.SeedQueue, $RepoRoot)
    }
    # 媒体库长列表：把夹具目录加进媒体库（相对路径按仓库根解析），扫描由应用异步跑完。
    # 抽屉/侧栏「列表末尾被底部胶囊压住」只在列表真的铺到底时拍得到，空库永远是居中空态。
    if ($s.SeedLibrary) {
        $runEnv['PALUNE_SHOT_SEED_LIBRARY'] = [IO.Path]::GetFullPath($s.SeedLibrary, $RepoRoot)
    }
    # 截图落盘必须进隔离目录：默认目录是家目录，取证不该往用户家目录扔 PNG。
    if ($s.Actions -match 'screenshot') {
        $shotDir = Join-Path $OutDir 'shots'
        New-Item -ItemType Directory -Force -Path $shotDir | Out-Null
        if (-not $runEnv.ContainsKey('PALUNE_SHOT_SCREENSHOT_DIR')) {
            $runEnv['PALUNE_SHOT_SCREENSHOT_DIR'] = $shotDir
        }
    }
    $startParams.Environment = $runEnv

    $sw = [Diagnostics.Stopwatch]::StartNew()
    $proc = Start-Process @startParams
    $captured = $false

    if ($s.Mode -eq 'os') {
        if ($s.Wait -gt 0) { Start-Sleep -Milliseconds $s.Wait }
        $captured = Save-WindowShot -Proc $proc -Png $png
        $sw.Stop()
    } else {
        # 等图要分两段，别用一个总秒数：启动（Qt 起来 → QML 载入 → 窗口显示 → 首帧）随机器负载大幅漂移，
        # 抓图点（PALUNE_SHOT_DELAY）却是固定的。用「启动 + delay」的固定总和，慢机上必然撞线：
        # 2026-12-22 单跑 U9 拿到 qtReady=25579ms / qmlLoaded=35495ms / windowsShown=35641ms，
        # delay 9s 的场景全程 ~45s，而 30+9=39s 的预算怎么也等不到。改法：
        #   第一段 = 等日志出现 firstFrame（上限 150s，慢机 35s 的四倍还多）
        #   第二段 = 该时刻之后 delay + 25s（抓图 + 落盘 + 遮罩淡出）
        # 门槛取 firstFrame 而不是 windowsShown：窗口显示之后还要等首帧与布局落定，
        # 2026-12-22 U7 实测 windowsShown 1038ms 后卡在 mpv 上，按 windowsShown+30s 会算成 31s 直接判死。
        # 这样慢机不会误判，真跑飞了也不会无限等。
        $sceneLog = Join-Path $sceneCfg 'logs\palune.log'
        $delaySec = 0
        if ($s.Env.PALUNE_SHOT_DELAY) { $delaySec = [int]([int]$s.Env.PALUNE_SHOT_DELAY / 1000) }
        $startCapSec = 150
        $shownAt = $null
        while ($true) {
            if (Test-Path -LiteralPath $png) { $captured = $true; break }
            if ($proc.HasExited) { break }
            if (-not $shownAt -and (Test-Path -LiteralPath $sceneLog)) {
                if (Select-String -LiteralPath $sceneLog -Pattern 'firstFrame' -Quiet -ErrorAction SilentlyContinue) {
                    $shownAt = $sw.Elapsed.TotalSeconds
                }
            }
            $limit = if ($null -ne $shownAt) { $shownAt + $delaySec + 25 } else { $startCapSec }
            if ($sw.Elapsed.TotalSeconds -ge $limit) { break }
            Start-Sleep -Milliseconds 150
        }
        $sw.Stop()
        # 截图文件出现后仍可能在写入中：等大小稳定再杀进程，否则会拿到 0 字节。
        if ($captured) {
            $stable = 0; $last = -1
            while ($stable -lt 1500) {
                $len = (Get-Item -LiteralPath $png -ErrorAction SilentlyContinue).Length
                if ($len -gt 0 -and $len -eq $last) { $stable += 200 } else { $stable = 0; $last = $len }
                if ($stable -ge 400) { break }
                Start-Sleep -Milliseconds 200
            }
        }
    }

    $earlyExit = $proc.HasExited
    $exitCode = if ($earlyExit) { $proc.ExitCode } else { $null }
    if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
    if ($slowSrv -and -not $slowSrv.HasExited) { Stop-Process -Id $slowSrv.Id -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 300

    $bytes = if ($captured -and (Test-Path -LiteralPath $png)) { (Get-Item -LiteralPath $png).Length } else { 0 }
    if ($bytes -le 0) { $captured = $false }
    # 隐藏态场景（T2/T4/T6，4.8.1）：控制条隐藏后遮罩层本来就什么都不画，图里「没有控件」
    # 与「渲染坏了」长得一模一样，看图判等于没判。所以这类场景的判据改成读图旁边的
    # .state.json（应用侧每张图都会写一份 chromeVisible/chromeReveal 读数）：
    # 必须是 chromeVisible=false 且 chromeReveal≈0；图只作旁证，并在结果里标 blankOverlay。
    $shotState = $null
    $stateFile = "$png.state.json"
    if (Test-Path -LiteralPath $stateFile) {
        try { $shotState = Get-Content -LiteralPath $stateFile -Raw | ConvertFrom-Json } catch { $shotState = $null }
    }
    $expectHidden = [bool]$s.ExpectChromeHidden
    if ($expectHidden) {
        if (-not $shotState) {
            Add-Red $s.Id '静置隐藏态没有状态读数（缺 .state.json）：图是空的，没有读数就无法判断是隐藏生效还是渲染坏了'
        } else {
            $cv = [bool]$shotState.chromeVisible
            $cr = [double]$shotState.chromeReveal
            if ($cv -or $cr -gt 0.01) {
                Add-Red $s.Id ("静置隐藏未生效：chromeVisible={0} chromeReveal={1}（应为 false / 0）" -f $cv, $cr)
            }
        }
    }
    # 已知缺口（KnownGap）机制保留，但 4.8.1 起 T2/T4/T6 不再用它：
    # 隐藏态改成「PALUNE_SHOT_PIN=pointer-away 钉住输入 + PALUNE_SHOT_ALLOW_BLANK 显式许可 + 读 .state.json」，
    # 图是空的但读数能判，就不该再以「拒存」当借口跳过判据。
    # 那是产品侧的正确行为，不是缺陷；真遇到时这条机制能让整轮不因为一张本该空的图判红。
    $knownGap = if ($s.KnownGap -and -not $captured -and $exitCode -eq 3) { [string]$s.KnownGap } else { '' }
    # exit 3 = 应用自己判「遮罩窗口没有渲染出任何内容」并拒存（AppController 里那道防假图守卫）。
    # 没声明 KnownGap 时这也算失败，但原因不是「进程提前退出」而是「抓到的是一张空覆盖层」——
    # 两种因由混在一个标签下，读报告的人会去查崩溃，实际该查的是抓图时机（见上方 PALUNE_SHOT_KEEP 注释）。
    $status = if ($captured) { 'OK' }
              elseif ($knownGap) { '已知缺口' }
              elseif ($exitCode -eq 3) { '空覆盖层（拒存）' }
              elseif ($earlyExit) { '进程提前退出' }
              else { '未拿到截图' }
    $errText = if (Test-Path -LiteralPath $stderr) { Get-Content -LiteralPath $stderr -Raw -ErrorAction SilentlyContinue } else { '' }
    if ($errText -and $errText.Length -gt 400) { $errText = $errText.Substring(0, 400) }
    $openName = if ($s.Open) { Split-Path $s.Open -Leaf } else { '' }

    $results += [pscustomobject]@{
        id = $s.Id; chain = $s.Chain; title = $s.Title; theme = $s.Theme; mode = $s.Mode
        actions = $s.Actions; open = $openName; startupLibrary = [bool]$s.Env.PALUNE_SHOT_STARTUP_LIBRARY
        status = $status; elapsedMs = [int]$sw.ElapsedMilliseconds
        png = if ($captured) { Split-Path $png -Leaf } else { '' }
        pngBytes = $bytes; exitCode = $exitCode; stderr = $errText; knownGap = $knownGap
        declaredGap = [bool]$s.KnownGap; expectChromeHidden = $expectHidden
        blankOverlay = [bool]($shotState -and $shotState.blankOverlay)
        chromeVisible = if ($shotState) { [bool]$shotState.chromeVisible } else { $null }
        chromeReveal = if ($shotState) { [double]$shotState.chromeReveal } else { $null }
    }
    Write-Host ("[{0}] {1} {2}ms {3} {4}B" -f $s.Id, $status, [int]$sw.ElapsedMilliseconds, $s.Mode, $bytes)
}

# 逐帧核对：qml 抓图只含覆盖层（视频区是黑），逐帧必须走系统级抓图——
# 两张图若像素几乎一致，就说明 frame-step 根本没推进画面。
function Compare-ShotPixels {
    param([string]$A, [string]$B)
    if (-not (Test-Path -LiteralPath $A) -or -not (Test-Path -LiteralPath $B)) { return -1 }
    $ia = [System.Drawing.Bitmap]::FromFile($A)
    $ib = [System.Drawing.Bitmap]::FromFile($B)
    try {
        if ($ia.Width -ne $ib.Width -or $ia.Height -ne $ib.Height) { return -1 }
        $w = $ia.Width; $h = $ia.Height
        $stepX = [Math]::Max(1, [int]($w / 240)); $stepY = [Math]::Max(1, [int]($h / 150))
        $total = 0; $diff = 0
        for ($y = 0; $y -lt $h; $y += $stepY) {
            for ($x = 0; $x -lt $w; $x += $stepX) {
                $pa = $ia.GetPixel($x, $y); $pb = $ib.GetPixel($x, $y)
                $total++
                if ([Math]::Abs($pa.R - $pb.R) -gt 6 -or [Math]::Abs($pa.G - $pb.G) -gt 6 -or [Math]::Abs($pa.B - $pb.B) -gt 6) { $diff++ }
            }
        }
        if ($total -eq 0) { return -1 }
        return [double]$diff / [double]$total
    } finally {
        $ia.Dispose(); $ib.Dispose()
    }
}
# I3 落盘核对：截图必须真的写出文件，且文件名是「片内时间码」（A9 判据「文件名可读」）。
# 只拍 toast 不算数——toast 说的是文件名，文件不存在就是自证其谎。
$shotDir = Join-Path $OutDir 'shots'
if (Test-Path -LiteralPath $shotDir) {
    $shots = @(Get-ChildItem -LiteralPath $shotDir -Filter *.png)
    if ($shots.Count -eq 0) {
        throw "截图场景没有产出文件：A9 的「截图能落地」没有任何证据。"
    }
    # 同一秒重复截图会因重名追加 "-N"（screenshotToDir 的既有行为），后接编号也要算合法。
    $bad = @($shots | Where-Object { $_.BaseName -notmatch '-\d{2}h\d{2}m\d{2}s(-\d+)?$' })
    if ($bad.Count -gt 0) {
        throw ("截图文件名不是片内时间码：" + (($bad | ForEach-Object { $_.Name }) -join ', '))
    }
    Write-Host ("截图落盘核对通过：{0} 个文件，均为「影片名-hhmmss」时间码命名" -f $shots.Count)
}
# 逐帧判定：I5（+1 帧）与 I6（+3 帧）必须画面不同，否则「逐帧」只是按键回声。
# 只在真跑了逐帧场景时判：shots 目录会被其它截图场景（A9/L5/L6）写进来。
$frameScenes = @($results | Where-Object { $_.actions -match 'frameStepForward' -and $_.chain -match 'I 主链路' })
$shotDir = Join-Path $OutDir 'shots'
$frameFiles = @()
if ($frameScenes.Count -ge 2 -and (Test-Path -LiteralPath $shotDir)) {
    $frameFiles = @(Get-ChildItem -LiteralPath $shotDir -Filter '*.png' | Sort-Object Name | ForEach-Object { $_.FullName })
}
$f1 = if ($frameFiles.Count -ge 1) { $frameFiles[0] } else { '' }
$f3 = if ($frameFiles.Count -ge 2) { $frameFiles[1] } else { '' }
try {
if ($f1 -and $f3 -and (Test-Path -LiteralPath $f1) -and (Test-Path -LiteralPath $f3)) {
    $ratio = Compare-ShotPixels -A $f1 -B $f3
    if ($ratio -lt 0) {
        Write-Host '[WARN] 逐帧比对跳过：两张图尺寸不一致或读不出'
    } elseif ($ratio -lt 0.005) {
        throw ("逐帧没有改变画面：+1 帧与 +3 帧落盘帧差异只有 {0:P2}，frame-step 没有生效" -f $ratio)
    } else {
        Write-Host ("逐帧核对通过：+1 帧与 +3 帧落盘帧差异 {0:P2}" -f $ratio)
    }
}
} catch { Add-Red 'I5/I6-逐帧' $_.Exception.Message }
# 字幕样式判定（A6）：同一帧、两套样式各一张 mpv 截图，字幕块必须真的变了。
# 只比应用内抓图没意义——字幕由 libass 画在 mpv 子窗里，QML 抓图看不到。
$styleScenes = @($results | Where-Object { $_.actions -match 'screenshot' -and $_.open -match '23-subs' })
try {
if ($styleScenes.Count -ge 2 -and (Test-Path -LiteralPath $shotDir)) {
    # 同一秒两次截图：第二张会带 "-1" 后缀。按写入时间取最新的两张，避免跨轮残留。
    $styleShots = @(Get-ChildItem -LiteralPath $shotDir -Filter '23-subs-480p-*.png' |
        Sort-Object LastWriteTime | Select-Object -Last 2)
    if ($styleShots.Count -lt 2) {
        throw ("字幕样式对照截图不足：只有 {0} 张，样式改了画面有没有变无从判断。" -f $styleShots.Count)
    }
    $ratio = Compare-ShotPixels -A $styleShots[0].FullName -B $styleShots[1].FullName
    if ($ratio -lt 0) {
        throw "字幕样式对照比对失败：两张截图尺寸不一致或读不出。"
    } elseif ($ratio -lt 0.005) {
        throw ("字幕样式改了但画面几乎没变：字号 15→34、描边 1→3 之后差异只有 {0:P2}" -f $ratio)
    } else {
        Write-Host ("字幕样式核对通过：默认 vs 放大 画面差异 {0:P2}（{1} vs {2}）" -f $ratio, $styleShots[0].Name, $styleShots[1].Name)
    }
}
} catch { Add-Red 'A6-字幕样式' $_.Exception.Message }
# 控制条显隐判定（T 链）：逐主题比「钉住 vs 静置」两张。
# 这条判据防的不是产品代码，是取证链路：抓图前那段强制常显一旦复活，
# 两张图会重新变成同一张常显图，而运行记录照样是 OK、字节数也照样有值。
# 另外判「静置那张整窗全暗」——只比差异不够：B 主题的技术信息条若没跟着一起走，
# 两张图差异依然很大（9% 以上），但用户看到的是"控件藏了一半"，差异判据放它过去。
function Measure-BrightPixels {
    param([string]$Png)
    $bmp = [System.Drawing.Bitmap]::FromFile($Png)
    try {
        $w = $bmp.Width; $h = $bmp.Height
        $sx = [Math]::Max(1, [int]($w / 480)); $sy = [Math]::Max(1, [int]($h / 300))
        $total = 0; $bright = 0
        for ($y = 0; $y -lt $h; $y += $sy) {
            for ($x = 0; $x -lt $w; $x += $sx) {
                $c = $bmp.GetPixel($x, $y)
                $total++
                if ((0.299 * $c.R + 0.587 * $c.G + 0.114 * $c.B) -gt 60) { $bright++ }
            }
        }
        if ($total -eq 0) { return -1 }
        return [double]$bright / [double]$total
    } finally {
        $bmp.Dispose()
    }
}
$chromeShots = @($results | Where-Object { $_.chain -match 'T 控制条显隐' })
$chromeThemes = @($chromeShots | Group-Object theme | Sort-Object Name)
foreach ($g in $chromeThemes) {
  try {
    $theme = $g.Name
    $pinShot = @($g.Group | Where-Object { $_.id -match '钉住热区' })[0]
    $idleShot = @($g.Group | Where-Object { $_.id -match '静置隐藏' })[0]
    if (-not ($pinShot -and $idleShot -and $pinShot.png -and $idleShot.png)) {
        # 静置那张是已知缺口时，不拿它当缺陷：覆盖层全透明本来就是这个场景要证明的事，
        # 抓图器拒存空图因此拿不到文件。这时仍要判钉住那张——控制条该出现时必须出现，
        # 否则「静置确实藏了」就没有对照组，反而会把「压根不显示」误读成「藏得干净」。
        if ($pinShot -and $pinShot.png -and $idleShot -and $idleShot.knownGap) {
            $pinOnlyBright = Measure-BrightPixels -Png (Join-Path $OutDir $pinShot.png)
            if ($pinOnlyBright -lt 0) { throw ("主题 {0} 的钉住截图读不出，无法判「控制条有显示」" -f $theme) }
            if ($pinOnlyBright -lt 0.0005) {
                throw ("主题 {0} 钉住热区那张没有控件亮像素（{1:P3}，阀 0.05%）：控制条压根没显示，钉住与否无从比较" -f $theme, $pinOnlyBright)
            }
            Write-Host ("控制条显隐：主题 {0} 只判钉住一张（亮像素 {1:P3}）——静置隐藏态是已知缺口 {2}：覆盖层全透明被防假图守卫拦下，需要产品侧给「空图合法」的显式许可才能取证" -f $theme, $pinOnlyBright, $idleShot.knownGap)
            continue
        }
        throw ("主题 {0} 的控制条显隐对照不全（钉住 / 静置各需一张有效截图）" -f $theme)
    }
    $pinPath = Join-Path $OutDir $pinShot.png
    # 钉住那张任何时候都必须有、且必须有控件亮像素：否则「静置确实藏了」没有对照组，
    # 「控制条压根不显示」会被读成「藏得干净」。
    $pinBright = Measure-BrightPixels -Png $pinPath
    if ($pinBright -lt 0) { throw ("主题 {0} 的钉住截图读不出，无法判「控制条有显示」" -f $theme) }
    if ($pinBright -lt 0.0005) {
        throw ("主题 {0} 钉住热区那张没有控件亮像素（{1:P3}，阀 0.05%）：控制条压根没显示，钉住与否无从比较" -f $theme, $pinBright)
    }
    if (-not ($idleShot -and $idleShot.png)) {
        if ($idleShot -and $idleShot.knownGap) {
            Write-Host ("控制条显隐：主题 {0} 只判钉住一张（亮像素 {1:P3}）——静置隐藏态是已知缺口 {2}：覆盖层全透明被防假图守卫拦下，需要产品侧给「空图合法」的显式许可才能取证" -f $theme, $pinBright, $idleShot.knownGap)
            continue
        }
        throw ("主题 {0} 的控制条显隐对照不全（钉住 / 静置各需一张有效截图）" -f $theme)
    }
    $idlePath = Join-Path $OutDir $idleShot.png
    # 尺寸先对齐：两张图尺寸不同时像素比对无从谈起，而尺寸不同本身就说明
    # 「钉住的窗口尺寸」没终局——2026-12-20 实测同一条命令一次 1440x900、一次 1440x809，
    # 差在「贴合视频比例」的异步重试抢在钉尺寸之后改了高度。
    $pinBmp = [System.Drawing.Bitmap]::FromFile($pinPath)
    $idleBmp = [System.Drawing.Bitmap]::FromFile($idlePath)
    try {
        if ($pinBmp.Width -ne $idleBmp.Width -or $pinBmp.Height -ne $idleBmp.Height) {
            throw ("主题 {0} 的控制条显隐对照尺寸不一致（{1}x{2} vs {3}x{4}）：钉住的窗口尺寸被别的逻辑改过，同一条命令两次的证据不可比" -f
                $theme, $pinBmp.Width, $pinBmp.Height, $idleBmp.Width, $idleBmp.Height)
        }
    } finally {
        $pinBmp.Dispose(); $idleBmp.Dispose()
    }
    $ratio = Compare-ShotPixels -A $pinPath -B $idlePath
    if ($ratio -lt 0) {
        throw ("主题 {0} 的控制条显隐对照比对失败：截图读不出。" -f $theme)
    }
    $idleBright = Measure-BrightPixels -Png $idlePath
    if ($idleBright -lt 0) { throw ("主题 {0} 的静置截图读不出，无法判「整窗全暗」" -f $theme) }
    # 已知缺口场景（静置隐藏态）单独一档：本机屏幕 640×480 而窗口 1600×900，真实指针必然
    # 落在窗内，指针一进热区控制条就不隐藏——于是「有没有拍到隐藏态」取决于指针运气，而不是
    # 产品行为。这种场景不判红（否则整轮走查变成随机红），但也不冒充通过：只报本次能不能用。
    if ($idleShot.knownGap -or $idleShot.declaredGap) {
        if ($idleBright -le 0.0002) {
            Write-Host ("控制条显隐：主题 {0} 静置态本次可用（亮像素 {1:P3}，与钉住差异 {2:P2}）" -f $theme, $idleBright, $ratio)
        } else {
            Write-Host ("控制条显隐：主题 {0} 静置态本次未取证（亮像素 {1:P3}，与钉住差异 {2:P2}）：指针没被钉住时控制条不会隐藏——4.8.1 起静置场景应带 PALUNE_SHOT_PIN=pointer-away，这个分支只留给声明了 KnownGap 的旧场景" -f $theme, $idleBright, $ratio)
        }
        continue
    }
    # 静置那张必须整窗全暗（实测三主题 0.000%，钉住那张 0.16%–0.65%）：
    # 阈值取 0.02% 留出抗锯齿与滚动字幕的余量，同时远小于任何一层控件留下的亮像素。
    if ($ratio -lt 0.005) {
        throw ("主题 {0} 的控制条显隐两张对照几乎一样（差异 {1:P2}）：钉住热区与静置隐藏拍成了同一张，抓图前的强制常显又回来了" -f $theme, $ratio)
    }
    if ($idleBright -gt 0.0002) {
        throw ("主题 {0} 隐藏态还有亮像素 {1:P3}（阀 0.02%）：控制条只藏走了一部分，面板/信息条之类的控件留在了画面上" -f $theme, $idleBright)
    }
    Write-Host ("控制条显隐核对通过（主题 {0}）：钉住 vs 静置 画面差异 {1:P2}，亮像素 {2:P3} vs {3:P3}" -f $theme, $ratio, $pinBright, $idleBright)
  } catch { Add-Red ("T-控制条-" + $g.Name) $_.Exception.Message }
}
# 冷启动判据（A1）：日志里的 interactive 打点＝覆盖层开始淡出、界面可点的时刻。
# 只对「无文件冷启动」成立：有文件时遮罩要等首帧，那段归 A4，混在一起会把两个阶段算成一个。
#
# 2026-12-28 重订口径（原口径：绝对 1500ms）。原口径在两台机器上互相打架：
#   开发机 200% DPI 连跑上限 1277ms → 定了 1500（+18% 余量）；
#   验证机实测 qtReady→qmlLoaded 稳定约 1.9s、interactive 恒在 2.1–2.5s，从未有一次低于 1500。
# 先怀疑「冷读」并做了丢弃式预热，预热前后读数几乎不变（2273 / 2092 / 2482）——冷读假说被实测否掉，
# 差价是 QML 树加载成本，属机器差异。于是 1500ms 这条门槛在这台机器上必红，红了也不说明产品变慢，
# 它测的是「哪台机器」。判据要能区分「比本机以前慢了」和「这台机器本来就慢」。
# 现口径三条，**只对 A1（无文件空态首启）成立**：
#   R1 时间轴必须齐（qtReady → qmlLoaded → firstFrame → interactive 都在，缺一条红）；
#   R2 本机回归：interactive ≤ 本机基线 ×(1+tolerancePct%) + toleranceMs（基线在 tools/qa/baselines/startup.json，
#      按「机器名|抓图尺寸」分条；换机器就换条目，不互相牵连）；
#   R3 绝对天花板 4000ms：跟基线无关，只管「这台机器上还开得起来」。
# 别的场景只记时间轴、不判时长：借 A1 的门槛没证据，第五轮就误红两条
# （Y2 6928 / Y22 4924ms，单跑复测 2004 / 2055ms —— 全量长跑里的瞬时争用）。
# 没有基线的新机器只判 R3 并打印采样提示（不红）——否则每换一台机器都要重演一次今天的误判。
# 采样：pwsh -File tools\qa\run_experience_audit.ps1 -Only "A1-" -UpdateStartupBaseline
$coldChain = @($results | Where-Object { $_.chain -match 'J 冷启动' -or $_.id -match '^A1' })
if ($coldChain.Count -gt 0) {
    try {
        $logFiles = @(Get-ChildItem -LiteralPath $ConfigDir -Recurse -Filter 'palune.log' -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime)
        if ($logFiles.Count -eq 0) {
            throw "找不到 palune.log：冷启动时长无法判定（A1）"
        }
        # 每场景一个配置目录之后，日志按场景分散在各子目录：必须按写入时间把所有文件串起来再分组。
        # 只看最后一个文件（改动前的写法）会把 N 次启动读成 1 次，判据直接抛「分组不足」。
        $marks = @(foreach ($lf in $logFiles) {
            Select-String -Path $lf.FullName -Pattern '启动时间轴：(\w+) = (-?\d+)ms' |
                ForEach-Object { [pscustomobject]@{ Name = $_.Matches[0].Groups[1].Value; Ms = [int]$_.Matches[0].Groups[2].Value } }
        })
        $groups = @()
        $cur = @{}
        foreach ($m in $marks) {
            if ($m.Name -eq 'qtReady' -and $cur.Count -gt 0) { $groups += ,$cur; $cur = @{} }
            $cur[$m.Name] = $m.Ms
        }
        if ($cur.Count -gt 0) { $groups += ,$cur }
        $n = @($results).Count
        if ($groups.Count -lt $n) {
            throw ("日志启动分组不足：{0} 组 < 本轮 {1} 次启动（每次启动都应写一组启动时间轴）" -f $groups.Count, $n)
        }
        $tailGroups = $groups[($groups.Count - $n)..($groups.Count - 1)]
        $a1Samples = @()
        for ($i = 0; $i -lt $n; $i++) {
            $scene = $results[$i]
            $group = $tailGroups[$i]
            # R1：时间轴必须齐。缺打点说明那次启动没走到「可点」，或打点被删了 —— 两种都不能当通过。
            $missing = @(@('qtReady', 'qmlLoaded', 'firstFrame', 'interactive') | Where-Object { -not $group.ContainsKey($_) })
            if ($missing.Count -gt 0) {
                Add-Red ("{0}-冷启动" -f $scene.id) ("启动时间轴缺打点：{0}（判据不成立，不能当通过）" -f ($missing -join '、'))
                continue
            }
            $tv = [int]$group['interactive']
            $readSeg = [int]$group['qmlLoaded'] - [int]$group['qtReady']
            $phases = "qtReady {0} / qmlLoaded {1} / firstFrame {2} / interactive {3}ms（读盘段 {4}ms）" -f `
                $group['qtReady'], $group['qmlLoaded'], $group['firstFrame'], $tv, $readSeg
            # 每个场景的启动时间轴都记进 results：不判的场景也要留读数，
            # 否则以后查「这版启动是不是慢了」只能翻日志，而日志跑完就被清掉。
            $scene | Add-Member -NotePropertyName startup -NotePropertyValue ([pscustomobject]@{
                    qtReady     = [int]$group['qtReady']
                    qmlLoaded   = [int]$group['qmlLoaded']
                    firstFrame  = [int]$group['firstFrame']
                    interactive = $tv
                    readSeg     = $readSeg
                }) -Force
            # 时长判据只对 A1 成立：4000ms 天花板与基线都是用 A1 的无文件空态采出来的。
            # 2026-12-28 第五轮把门槛套到所有无文件场景，误红两条（Y2 6928ms / Y22 4924ms）。
            # 单跑复测这两条是 2004 / 2055ms，同批其余场景 1.9–2.6s —— 那两跳是全量长跑里的瞬时争用，
            # 既不是这两个场景的固有成本，也不是产品变慢。所以别的场景只记读数不判；
            # 要判就给它们各自采基线，不能借 A1 的。
            if ($scene.id -notmatch '^A1') {
                Write-Host ("启动时间轴（只记录）：{0} {1}" -f $scene.id, $phases)
                continue
            }
            $a1Samples += $tv
            if ($tv -gt 4000) {
                Add-Red ("{0}-冷启动" -f $scene.id) ("interactive {0}ms 超 4000ms 天花板（{1}）：这台机器上已经开不动" -f $tv, $phases)
                continue
            }
            if ($startupBaseline) {
                $lim = [int]($startupBaseline.interactiveMs * (1 + $startupBaseline.tolerancePct / 100) + $startupBaseline.toleranceMs)
                if ($tv -gt $lim) {
                    Add-Red ("{0}-冷启动" -f $scene.id) ("interactive {0}ms 超本机红阈 {1}ms（基线 {2}ms，本次 +{3:P0}；{4}）" -f `
                        $tv, $lim, $startupBaseline.interactiveMs, (($tv - $startupBaseline.interactiveMs) / $startupBaseline.interactiveMs), $phases)
                    continue
                }
                Write-Host ("冷启动：{0} interactive {1}ms ≤ 本机红阈 {2}ms（{3}）" -f $scene.id, $tv, $lim, $phases)
            } else {
                Write-Host ("冷启动：{0} interactive {1}ms（无本机基线，只判 4000ms 天花板；{2}）" -f $scene.id, $tv, $phases)
            }
        }
        if ($UpdateStartupBaseline -and $a1Samples.Count -gt 0) {
            # 一次运行只采样一个 A1：基线按「历次采样累积后取中位数」算，别让一次读数定生死。
            # 每跑一次 -UpdateStartupBaseline 追加一个样本（只留最近 9 个），中位数随之更新。
            $blob = if (Test-Path -LiteralPath $baselinePath) {
                Get-Content -LiteralPath $baselinePath -Raw -Encoding UTF8 | ConvertFrom-Json
            } else { [pscustomobject]@{ schemaVersion = 1; machines = @() } }
            $prev = @($blob.machines | Where-Object { $_.key -eq $machineKey })
            $hist = @()
            if ($prev.Count -gt 0 -and $prev[0].samples) { $hist = @($prev[0].samples | ForEach-Object { [int]$_ }) }
            $hist += @($a1Samples | ForEach-Object { [int]$_ })
            if ($hist.Count -gt 9) { $hist = @($hist[($hist.Count - 9)..($hist.Count - 1)]) }
            $sorted = @($hist | Sort-Object)
            $median = [int]$sorted[[int][Math]::Floor(($sorted.Count - 1) / 2)]
            $machines = @($blob.machines | Where-Object { $_.key -ne $machineKey })
            $machines += [pscustomobject][ordered]@{
                key = $machineKey
                interactiveMs = $median
                # 40% + 200ms：本机实测同构建连跑抖动区间 2092–2847ms（±27%），
                # 留窄了就是每轮抽签（实测 +15% 那档连红两次），留宽了才只抓真回归。
                tolerancePct = 40
                toleranceMs = 200
                sampledAt = (Get-Date -Format 'yyyy-MM-dd')
                samples = $hist
                note = 'A1 无文件冷启动 interactive：历次采样中位数；换机器另起一条'
            }
            $outBlob = [ordered]@{ schemaVersion = 1; machines = $machines }
            New-Item -ItemType Directory -Force -Path (Split-Path $baselinePath -Parent) | Out-Null
            [IO.File]::WriteAllText($baselinePath, ($outBlob | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding($false)))
            Write-Host ("冷启动基线已写入：{0} → interactive {1}ms（{2} 次采样中位数）" -f $machineKey, $median, $a1Samples.Count)
        }
    } catch {
        Add-Red 'A1-冷启动' $_.Exception.Message
    }
}
# 报告先落盘，判据红项最后统一 exit：证据不许被判据带走。
$results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $OutDir 'results.json') -Encoding UTF8

$md = @()
$md += '# Palune 体验走查原始记录'
$md += ''
$md += ('- 生成时间：' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
$md += ('- 可执行文件：`' + $Exe + '`')
$md += '- `qml` = 应用内截图（只含 QML 覆盖层，播放态视频区为黑）；`os` = 系统级窗口截图（含视频子窗与控件条）。'
$md += '- 判定：`OK` 产出截图；`已知缺口` = 该场景要证明的状态使覆盖层本就全透明、抓图器拒存空图（真值记在 knownGap）；`进程提前退出` / `未拿到截图` 记为缺陷候选。'
if ($startupBaseline) {
    $md += ('- 冷启动判据：本机基线 `{0}` interactive {1}ms，红阈 {2}ms（+{3}% +{4}ms），另加 4000ms 天花板。' -f `
        $machineKey, $startupBaseline.interactiveMs, [int]($startupBaseline.interactiveMs * (1 + $startupBaseline.tolerancePct / 100) + $startupBaseline.toleranceMs), $startupBaseline.tolerancePct, $startupBaseline.toleranceMs)
} else {
    $md += ('- 冷启动判据：本机 `{0}` 无基线，本轮只判 4000ms 天花板；回归判据需先 `-UpdateStartupBaseline` 采样。' -f $machineKey)
}
$md += ''
$md += '| 场景 | 链 | 说明 | 主题 | 方式 | 结果 | 启动→抓图 | 截图 |'
$md += '| --- | --- | --- | --- | --- | --- | --- | --- |'
foreach ($r in $results) {
    $md += ('| {0} | {1} | {2} | {3} | {4} | {5} | {6} ms | {7} |' -f $r.id, $r.chain, $r.title, $r.theme, $r.mode, $r.status, $r.elapsedMs, $(if ($r.png) { $r.png } else { '—' }))
}
if ($script:Reds.Count -gt 0) {
    $md += ''
    $md += ('## 判据红项（{0} 条）' -f $script:Reds.Count)
    $md += ''
    foreach ($r in $script:Reds) { $md += ('- ' + $r) }
}
$md | Set-Content -LiteralPath (Join-Path $OutDir 'summary.md') -Encoding UTF8

$failed = @($results | Where-Object { $_.status -ne 'OK' -and $_.status -ne '已知缺口' })
$gaps = @($results | Where-Object { $_.status -eq '已知缺口' })
$declared = @($results | Where-Object { $_.declaredGap })
Write-Host ''
Write-Host ("完成：{0} 个场景，{1} 个未拿到截图，{2} 个已知缺口（声明 {3} 条），判据红 {4} 条" -f $results.Count, $failed.Count, $gaps.Count, $declared.Count, $script:Reds.Count)
foreach ($g in $gaps) { Write-Host ("  已知缺口：{0}（{1}）" -f $g.id, $g.knownGap) }
foreach ($d in $declared) {
    Write-Host ("  声明缺口：{0} —— 静置隐藏态取证受真实指针影响，本次能不能用见上面该主题那一行" -f $d.id)
}
if ($script:Reds.Count -gt 0) {
    Write-Host ''
    Write-Host "判据红项（证据已写盘，红项只在这里列）："
    foreach ($r in $script:Reds) { Write-Host ("  [红] " + $r) }
}
Write-Host ("产物目录：{0}" -f $OutDir)
exit $(if ($failed.Count -gt 0 -or $script:Reds.Count -gt 0) { 1 } else { 0 })