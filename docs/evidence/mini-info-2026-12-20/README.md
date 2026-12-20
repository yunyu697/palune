# 迷你窗信息带（1.6.1 / UI 打磨方向 6）

对象：迷你模式（`qml/Main.qml` 的 `miniShell`），窗口几何固定 420×236（抓图 2× DPR → 840×472 像素）。

## 改前

- `before-A-mini-420x236.png`（A 主题、中文、未播放）：整个窗只有底部一条 48 高的 `miniBar`——播放/暂停、两条时间码夹着一根进度条、退出迷你。中间那枚胶囊是「迷你模式：Esc 或再按一次退出」的切换提示，2.6s 后自己消失。
- 问题：窗里没有任何地方说明**在放什么**。换成队列里第 5 集，看起来和前面 4 集完全一样；队列 > 1 时也没有切集入口，只能退出迷你回主窗。

## 改后

- `after-A-mini-info-420x236.png` / `after-B-mini-info-420x236.png` / `after-C-mini-info-420x236.png`：三个主题同一形态——顶部 32 高信息带写「文件名（去掉 `.mp4`、保留 `.1080p`）+ `2 / 3` + 上一集 / 下一集」。三张都走 `tokens`，没有主题分支。
- `after-A-mini-idle-420x236.png`：静置 2.5s 后的样子——信息带已淡出，画面只剩底栏，和改前一致。这张是把 `--ui-actions` 多推两步（`setWindowSize:420x236` 两次，无副作用）让抓图落在 1.6s 进场亮相之后拍的；不这么排，捕捉到的永远在亮相窗口内，分不清「常亮」和「短暂亮」。
- `after-A-mini-empty-420x236.png`：无文件时的空态。`PALUNE_SHOT_MINI_INFO=1` 已钉成常亮，信息带仍然不出现——空态没有「在放什么」可报，不该多一条黑带。
- `audit-S1-mini-info-420x236.png`：走查器新增场景 `S1-迷你信息条A` 的产物（`-Only '^S1'`），队列由 `qa/runtime/wide-queue` 铺 10 项，拍出 `1 / 10`。这张是自动回归用的，不依赖手工拼命令。

## 取证命令（可复现）

```powershell
$env:PALUNE_CONFIG_DIR       = 'qa\runtime\cfg-mini'
$env:PALUNE_SHOT_SEED_QUEUE  = 'qa\runtime\mini-samples'   # 三集 20s 测试片
$env:PALUNE_SHOT_MINI_INFO   = '1'                          # 钉住信息带
Palune.exe --ui-theme A --ui-actions 'nextEpisode,toggleMiniMode' --ui-capture out.png
```

- `PALUNE_SHOT_MINI_INFO` 是走查钩子（`WindowController::shotMiniInfoPeek`，只读常量），正常启动不生效。
- 抓图前会 `setChromeVisible(true)`，但迷你壳不读 `chromeVisible`，所以不影响这张图。
- 迷你态没有 `--ui-mini` 开关，靠 `--ui-actions toggleMiniMode`（`AppController` 把逗号分隔的步骤逐个派发给 `WindowController::action`，每步 +1400ms）。

## 已知边界

- 迷你窗里**不显示续播胶囊**（改前它和「Esc 退出」提示叠在画面正中）。`after-C-mini-info` 那张是从 00:09 接着放的，续播本身生效、只是不再弹那条胶囊。
- 队列 ≤ 1 时位置与两枚切集键都不出现，此时信息带只剩文件名。这条按代码读证（`miniHead.multi` 一个条件管三处），没有单独截图：`--open` 单文件不产生队列项，而 `openPath` 动作传绝对路径在本机会落到 `loading failed`，拍出来是错误页而不是迷你窗。