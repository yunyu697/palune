# 1.7.0 后界面收口：五项一次改完（2026-12-21）

拍法统一：`build-693\Release\Palune.exe`，浅色偏好用走查器的 `SeedSettings @{'ui.appearance'='light'}` 种，660 / 1440 两档窗宽，样本 `qa\runtime\samples\21-h264-480p-long60s.mp4`，库夹具 `qa\runtime\lib-40`（40 条、无封面）。改前图取上一轮同场景同参数（`qa\runtime\y_light2`，改前代码所拍），不是复用旧版号。

| 编号 | 缺陷 | 判据（改后读数） | 改前 | 改后 |
| --- | --- | --- | --- | --- |
| P1 | 浅色下 C 抽屉打开时，窗控三键是深灰圆钮压在白抽屉上 | `overVideo = hasFile && !drawerCovering`；660 与 1440 两档抽屉下三键均为界面档（浅底 + 深描边）；挤压列仍走 `float*`（三键已被右内距让进画面） | `p1-before-Y13-C抽屉.png` | `p1-after-Y13-C抽屉.png` |
| P2 | 设置 → 字幕的两处预览是白字压浅灰底 | 预览底板取固定影片底色 `stageVideo`（`#0b0c10`），不随主题 | `p2-p3-before-Y17-设置字幕.png` | `p2-p3-after-Y17-设置字幕.png` |
| P3 | 同一页出现「描边 1.0」与「描边 2.0」两个数 | 说明文字与设置行同取 `prefs.subtitleOutline`（显示 1.0），×2 的解释落在设置行 hint | 同上 | 同上 |
| P4 | 660 窄窗抽屉海报墙只有 2 列、单卡 226 宽 | `PosterGrid.columns(width, railMode)`：内容 453 → 3 列 151 宽；1440（内容 1000）仍 5 列 200，读数与改前一致 | `p4-before-660-C抽屉.png` | `p4-after-660-C抽屉.png` / `p4-after-1440-C抽屉.png` |
| P5 | 设置 → 媒体库「类型 / 登录方式」被撑杆顶到行两端（相隔 900） | 删中间撑杆，两组按 `spaceXL` 成组，行尾保留撑杆 | `p5-before-Y18-设置媒体库.png` | `p5-after-Y18-设置媒体库.png` |

## 反向核对（改完没把深色改坏）

`dark-C抽屉-1440.png`：深色下 C 抽屉打开，三键是深底板 + 浅字压深抽屉，仍可辨；本次只改「抽屉盖住时归界面档」，深色界面档本身就是深底，观感不变。

## 两处「以为是缺陷、量完不是」

- 抽屉头部「关闭」让位早就存在：`qml/LibraryPanel.qml:564` 的 `Layout.rightMargin: libraryPanel.drawerMode ? tokens.windowButtonsReserve : 0`，实测 8px 间隙就是这条 reserve，未改。
- 存储页「导入配置（重启生效）…」看着像文字溢出胶囊，像素量测：胶囊 536–844、文字 561–816，左内距 25 / 右内距 28，居中且平衡，不是缺陷。

## 全量门禁

八项 `tools/ci/`（含 `check_exe_deps`）+ `check_version.py`（1.7.0）+ `audit_contrast.py`（31 对 × 深浅）+ `--qml-check`（32 文件）+ `ctest` 25 例，全 0。走查器 Y 链 9 → 25 场景，浅色一轮 25 张、0 缺失（`qa\runtime\y_light4\`）。