# 迷你窗信息带（1.6.1 / UI 打磨方向 6）

对象：迷你模式（`qml/Main.qml` 的 `miniShell`），窗口几何固定 420×236（抓图 2× DPR → 840×472 像素）。

## 改前

- `before-A-mini-420x236.png`（A 主题、中文、未播放）：整个窗只有底部一条 48 高的 `miniBar`——播放/暂停、两条时间码夹着一根进度条、退出迷你。中间那枚胶囊是「迷你模式：Esc 或再按一次退出」的切换提示，2.6s 后自己消失。
- 问题：窗里没有任何地方说明**在放什么**。换成队列里第 5 集，看起来和前面 4 集完全一样；队列 > 1 时也没有切集入口，只能退出迷你回主窗。

## 改后

- `after-A-mini-info-420x236.png` / `after-B-mini-info-420x236.png` / `after-C-mini-info-420x236.png`：三个主题同一形态——顶部 32 高信息带写「文件名（去掉 `.mp4`、保留 `.1080p`）+ `2 / 3` + 上一集 / 下一集」。三张都走 `tokens`，没有主题分支。
- `after-A-mini-idle-420x236.png`：静置 2.5s 后的样子——信息带已淡出，画面只剩底栏，和改前一致。这张是把 `--ui-actions` 多推两步（`setWindowSize:420x236` 两次，无副作用）让抓图落在 1.6s 进场亮相之后拍的；不这么排，捕捉到的永远在亮相窗口内，分不清「常亮」和「短暂亮」。**图取自悬停规则修正后的二进制（2026-12-20 二次抓取，7,636 B）**，即「鼠标不在窗内时仍会淡出」这条回归。
- `after-A-mini-hover-420x236.png`：钉住「鼠标在窗内」这一版。抓图时点同样是进场 4.2s 后，信息带仍在常亮——这是**悬停不淡出**那条规则的证据（为什么不是真鼠标，见下节取证能力边界）。
- `after-A-mini-empty-420x236.png`：无文件时的空态。`PALUNE_SHOT_MINI_INFO=1` 已钉成常亮，信息带仍然不出现——空态没有「在放什么」可报，不该多一条黑带。
- `audit-S1-mini-info-420x236.png`：走查器新增场景 `S1-迷你信息条A` 的产物（`-Only '^S1'`），队列由 `qa/runtime/wide-queue` 铺 10 项，拍出 `1 / 10`。这张是自动回归用的，不依赖手工拼命令。

## 悬停规则（2026-12-20 修正）

- 判据只有「鼠标在不在这个小窗里」一个源：`miniShell.hovered`（由整窗 `HoverHandler` 的 `onHoveredChanged` 写）。`hovered == true` 时 `hideTimer.stop()` + `opacity = 1`，鼠标不动多久都不排淡出；`hovered == false` 才按 `holdMs` 起表。
- 为什么不能拿 `onPointChanged` 当续期信号：那样「鼠标停着不动」等于「没在续期」，2.5s 后信息带淡出，而切集键 `enabled` 绑的是 `opacity > 0.5`——按钮还在原地看着见，却点不动，要晃一下鼠标才恢复。第二轮起 `onPointChanged` 已删。
- 亮相时长定稿：进场与换片都走 `miniHead.flashMs = 1600`（用户 2026-12-20 确认「先按 1.6 做」）；静置阈值仍 `holdMs = 2500`。
- 取证能力边界：真鼠标进不了窗（CLI 无鼠标注入；`SetCursorPos` + `EnumWindows` 在本机工具进程里全部落空——枚举拿不到任何 Palune 顶层窗口、`MainWindowHandle` 恒为 0，说明这套进程不在 Palune 的交互桌面上），所以改走**钉住输入**的钩子：`PALUNE_SHOT_MINI_HOVER=1` 把 `miniShell.hovered` 钉成 true。它不绕过规则（`hideTimer` 仍按真实路径跑，只是「鼠标在不在」这个输入恒为真），拍出来的 `after-A-mini-hover-420x236.png` 是**进场 4.2s 后**仍在常亮的一版——已经越过 1.6s 亮相窗口与 2.5s 静置阈值。
- 对照三张（同一命令，只差一个环境变量）：`after-A-mini-info`（钉 opacity，28,553 B）· `after-A-mini-hover`（钉 hovered，15,613 B）· `after-A-mini-idle`（都不钉，7,636 B）。字节差主要来自视频帧内容，判据看画面：前两张信息带在、第三张不在。

## 取证命令（可复现）

```powershell
$env:PALUNE_CONFIG_DIR       = 'qa\runtime\cfg-mini'
$env:PALUNE_SHOT_SEED_QUEUE  = 'qa\runtime\mini-samples'   # 三集 20s 测试片
$env:PALUNE_SHOT_MINI_INFO   = '1'                          # 钉住信息带（绕过规则，只看版式）
# $env:PALUNE_SHOT_MINI_HOVER = '1'                         # 钉住「鼠标在窗内」（走真实规则）
Palune.exe --ui-theme A --ui-actions 'nextEpisode,toggleMiniMode' --ui-capture out.png
```

- `PALUNE_SHOT_MINI_INFO` 是走查钩子（`WindowController::shotMiniInfoPeek`，只读常量），正常启动不生效。
- 抓图前会 `setChromeVisible(true)`，但迷你壳不读 `chromeVisible`，所以不影响这张图。
- 迷你态没有 `--ui-mini` 开关，靠 `--ui-actions toggleMiniMode`（`AppController` 把逗号分隔的步骤逐个派发给 `WindowController::action`，每步 +1400ms）。

## 已知边界

- 迷你窗里**不显示续播胶囊**（改前它和「Esc 退出」提示叠在画面正中）。`after-C-mini-info` 那张是从 00:09 接着放的，续播本身生效、只是不再弹那条胶囊。
- 队列 ≤ 1 时只剩文件名：位置与两枚切集键一起隐藏（`miniHead.multi` 一个条件管三处），信息带本身仍在。这条按代码读证，没有单独截图：`--open` 单文件不产生队列项，而 `openPath` 动作传绝对路径在本机会落到 `loading failed`，拍出来是错误页而不是迷你窗。