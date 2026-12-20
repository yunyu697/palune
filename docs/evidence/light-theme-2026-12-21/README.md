# 浅色主题取证（2026-12-21，1.7 未发布）

命令：`pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Only '^Y' -Exe build-693\Release\Palune.exe -OutDir qa\runtime\y4`
（Y7 为同参数补拍的深色对照，`[ui] appearance = "dark"`。）

| 图 | 场景 | 看什么 |
| --- | --- | --- |
| `Y1-深色-空态.png` | A / 1440×900 / 深色 / 空态 | 深色观感与改动前一致：主窗底色、文字层级、窗口三键 |
| `Y2-浅色-空态.png` | A / 1440×900 / 浅色 / 空态 | 白卡片、`textFaint` 次要行、「打开文件夹」描边按钮可辨 |
| `Y3-浅色-设置通用页.png` | 设置 / 1020×900 / 浅色 / 页 0 | 「外观 → 明暗」行显示「浅色」、hint 完整；下方「布局」卡片独立成组 |
| `Y4-浅色-播放控制条.png` | A / 1440×900 / 浅色 / 播放中 / 控制条钉住 | 控制条白底板、图标与时间码深色可读、进度深棕、顶栏文件名与 `PALUNE` 走 `float*` |
| `Y5-浅色-媒体库.png` | `openLibrary` + `SeedLibrary` / 浅色 | 面板白、封面 `MP4`/`MKV` 徽标仍深底板浅字、海报区浅灰 |
| `Y6-浅色-播放队列.png` | `openQueue` + `SeedQueue` / 浅色 | 当前行 `accentSoft` 底 + 左缘强调条、组头图标已随明暗变深 |
| `Y7-深色-播放控制条.png` | 同 Y4，深色 | 深色下图标改用 `TintedIcon` 着色后与改动前观感一致（`tokens.text` 本就是 `#e8eaee`） |

## 取证的边界

- `--ui-capture` 只抓 Qt 壳层，mpv 画面在独立子窗，所以「播放中」那张画面区恒为黑，判据看控件与时间码、不看像素。
- 压在画面上的东西（窗控三键、封面徽标、控制条浮层字）在浅色下仍用深色底板与浅字，这是设计决定，不是漏改：它们叠在任意亮度的素材上，跟着变浅就丢了可读性。对应令牌就是 `float*` 那一族。

## 走查器的 Y 链

六条场景写在 `tools/qa/run_experience_audit.ps1` 的「Y 链：明暗主题」段，每场景独立配置目录并用 `SeedSettings = @{ 'ui.appearance' = 'light' | 'dark' }` 种偏好，冷启动第一条可能拍到 0B，重跑一次即可。