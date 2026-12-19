# 1.6.0 证据

| 文件 | 内容 | 抓法 |
|---|---|---|
| `mini-mode.png` | 迷你模式整窗：24px 拖拽带 + 底栏（暂停按钮 / `00:04` / 进度条 / `00:30` / 退出迷你图标）+ 居中提示「迷你模式：Esc 或再按一次退出」 | `Palune.exe --open <mp4> --ui-actions "toggleMiniMode" --ui-capture docs\evidence\1.6.0\mini-mode.png`，`PALUNE_SHOT_DELAY=2500` |

已知限制：图里视频区域是黑的。mpv 在 Windows 上用独立子表面渲染，`--ui-capture` 抓的是 Qt 窗口，抓不到那一层画面——这是 1.5.0 起就有的抓图限制，不是播放失败（同一张图里时间码在走、进度条有位置）。迷你壳层、底栏控件、提示文案都取自 Qt 层，因此这张图只证壳层排版，画面内容与真机观感仍属 `docs/manual-acceptance.md` §4。