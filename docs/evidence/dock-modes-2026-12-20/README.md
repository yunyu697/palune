# 侧栏占位：悬浮 / 挤压（2026-12-20）

对应 `docs/DESIGN-SYSTEM.md` §11.1f、`CHANGELOG.md` `[未发布]`、`docs/HANDOFF.md` §0。

## 抓图口径

同一二进制 `build-693\Release\Palune.exe`（含本轮改动），参数一致，只换 `settings.toml` 的 `[ui] panelDock`：

```
Palune.exe --ui-theme A --open build\qa\p0-media\base.mkv --ui-actions openLibrary|openQueue \
           --ui-size 1440x900 --ui-capture <png>
PALUNE_CONFIG_DIR=<隔离目录>  PALUNE_SHOT_LIBRARY_STATE=on
```

设置页：`--ui-panel settings` + `PALUNE_SETTINGS_PAGE=5`、`PALUNE_SHOT_SETTINGS_WIDTH=1020`、`PALUNE_SHOT_SETTINGS_HEIGHT=900`。

| 文件 | 状态 | 该看什么 |
| --- | --- | --- |
| `float-library.png` | A + 悬浮 + 媒体库 | 面板是卡片（圆角 + 描边 + 右缘 12），下沿停在控制条上沿；控制条满宽到 1420 |
| `float-queue.png` | A + 悬浮 + 队列 | 与库同一槽位：顶 92、底 94、右缘同一条；控制条同样满宽 |
| `squeeze-library.png` | A + 挤压 + 媒体库 | 面板通高贴右缘成一列（无圆角描边、左缘 1px 分隔）；控制条右缩到列左侧；窗控停在画面右缘 |
| `squeeze-queue.png` | A + 挤压 + 队列 | 与库同一列宽同一几何；队列内容从列顶 `dockTop + spaceM` 起 |
| `settings-media-library.png` | 设置 → 媒体库 | 「侧栏打开方式」行，右侧 `SettingCycle` 显示「悬浮」，下方 hint 一行 |

## 对象 → 选择器 → 出处

> 时效说明（2026-12-20 晚）：本表是当轮读数，行号指向当轮提交。当天后续把让位判定收进
> `qml/components/Dock.js`（`squeezePanel` / `columnWidth` / `chromeReserve`），并删掉
> `dockSqueezeReserveAt` 与 `libraryDockReserve` 两个第二写者；挤压档也由「仅 A」放开到
> 「队列三主题」。B / C 的读数见 `docs/evidence/dock-modes-bc-2026-12-20/`，现行口径见
> `docs/DESIGN-SYSTEM.md` §11.1f。本表保留作改前基线与行号追溯，不再逐条维护。

| 对象 | 绑定 | 出处 |
| --- | --- | --- |
| 配置项 | `ui.panelDock`（float / squeeze，写坏回落 float） | `src/settings/Preferences.cpp:90`、`:286`、`:834`；`Preferences.h:145`、`:272`、`:409` |
| 槽位预算 | `dockTopAt(themeId)` / `dockBottomAt(themeId)` | `qml/tokens/Tokens.qml:242`、`:250` |
| 挤压预留 | `dockSqueezeReserveAt(winWidth, compact)` | `qml/tokens/Tokens.qml:260` |
| 画面内缩 | `win.setVideoInsets(0,0,dockColumnWidth,0)` | `qml/Main.qml:69`、`:70`、`:72`、`:75` |
| 控制条让位 | `barWidth` 扣预留；`bottomBar.rightMargin` | `qml/layouts/LayoutA/LayoutA.qml:18`、`:21`、`:24`、`:124` |
| 顶栏随画面收窄 | `topBar` 与空态 `WindowButtons` 的 `rightMargin` | `qml/layouts/LayoutA/LayoutA.qml:58`、`:75` |
| 队列双形态 | `squeeze` / `columnWidth` + `dock` 宽高圆角描边 | `qml/QueuePanel.qml:46`、`:48`、`:50`、`:51`、`:127`–`:137`、`:154` |
| 媒体库双形态 | `squeezeRail` / `railColumnWidth` + `card` 几何 | `qml/LibraryPanel.qml:465`、`:468`、`:473`–`:505` |
| 设置项一行 | `SettingRow`「侧栏打开方式」+ `SettingCycle` | `qml/SettingsPanel.qml:2530`–`:2539` |

## 结论

- 悬浮 = 高度让位（面板夹在顶栏与控制条之间，视频与控制条尺寸不变）；挤压 = 宽度让位（面板贴右缘成整列，视频与控制条一起左收，顶栏同步收窄）。
- 两档共用同一槽位预算与同一列宽（360 / 紧凑 240），队列与库不再各算一套。
- 挤压仅对 A 主题生效（B 居中模态面板、C 抽屉都不是右侧整列），B/C 队列恒悬浮。