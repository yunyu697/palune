# 播放队列浮窗 / 分组 / 目录监控 / 图标取证（2026-12-17）

本轮四条用户诉求的落地取证（1.1 第一批）：

1. 「很多按钮做成图标会更美观，图标用 SVG，不要出现模糊或没对齐的问题」
2. 「播放列表要增加固定按钮，让播放列表常驻，未固定的情况下在列表区域外点击鼠标自动隐藏」
3. 「播放列表内需要按文件夹来对内容分组，并提供【监控播放文件夹】设置，自动添加新增文件、删除失效文件」
4. 「播放列表不是全高的，做成让位的方式有点别扭，目前这个样式做成浮窗会更好」

> 上一版「右侧停靠 + 挤压画面」的证据在 `../queue-dock-2026-12-17/`，**形态已被本目录取代**：
> 面板不是全高，挤压后画面右缘会多出一条空带，用户要求改浮窗，`setVideoInsets` 让位机制整体删除。

## 判据

| # | 判据 | 证据 |
|---|---|---|
| 1 | 队列是浮在画面上方的浮窗，不再缩画面（`applyQueueInsets`/`queueDockReserve` 已删除） | `f-A-1440.png`：画面空态卡居中不变、队列浮窗压在最右侧；`grep queueDockReserve src/` 为空 |
| 2 | 面板距顶部胶囊、距底部控制条都留白，不压任何常驻控件 | `f-A-1440.png` / `f-C-1440.png`：浮窗上沿在标题胶囊之下、下沿在「最近打开」之后收住 |
| 3 | 固定按钮生效并高亮；固定后点面板外不收起 | `f-A-1440-pinned.png`（pin 金色高亮）；固定/未固定两种点击语义由 gcu 实测：未固定点空白 → 面板消失，固定后点空白 → 面板仍在 |
| 4 | 按文件夹分组，组头带文件夹图标与条数 | `f-A-1440.png`：`Season 01 2` / `samples 3` 两个组头 |
| 5 | 窄窗 1000×640 下 5 条全部可见、无半截末行、无滚动条抢位 | `f-A-1000.png` |
| 6 | 图标全是 SVG（矢量），按钮 32×32 热区、图标按 `Screen.devicePixelRatio` 取源尺寸，不糊 | `f-A-1440.png` 顶部 5 个图标按钮（+ / 排序 / 保存 / 载入 / 同步 / 清空），AX 树里各自带无障碍名 |
| 7 | 新文件自动入队、删文件自动出队、重复扫描不重复入队 | `watch-probe.log`：`新增 1 项` → `新增 0 项` → `移除失效 1 项` |
| 8 | 设置页「播放」有独立的「播放队列」区块（开关 + 监控目录 + 添加/移除/立即同步） | `f-settings-play.png`（页顶）、`f-settings-playscroll.png`（滚到区块） |

## 复现

```powershell
pwsh -File .\shoot-float.ps1        # 造片源 + 两套隔离配置 + 7 张图
```

- 截图入口：`Palune.exe --ui-panel queue|settings --ui-theme A|C --ui-capture <png> --ui-size WxH`
- 新钩子：`PALUNE_SHOT_SETTINGS_SCROLL_AFTER=<px>`（切到设置页后再滚指定像素；旧 `PALUNE_SHOT_SETTINGS_SCROLL` 只切页前滚）
- 配置：`%PALUNE_CONFIG_DIR%\settings.toml` 的 `[queue] pinned / watchEnabled / watchFolders`，队列在 `queue.json`
- 真机交互（固定/点外收起）：`omni_device_use` 绑 `build\Release\Palune.exe`，`ctrl+shift+q` 开队列，点 `[300,570]`（面板外）

## 未取项

- B 主题的队列走自带检查器队列页，不在本目录重复取证（形态未变，见 `../queue-dock-2026-12-17/q2-B-1440.png`）。
- `bottomReserve` 按主题保留控制条高度，A 主题空态下浮窗底部会留一段空带：这是「不压控制条」的代价，代码注释已写明；若后续接受压控制条再收紧。