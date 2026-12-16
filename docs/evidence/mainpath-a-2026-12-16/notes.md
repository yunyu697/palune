# 主链路 A 首屏取证（2026-12-16）

对应 `docs/MAINPATH-1.0.md` §3 的 A2 / A3 / A10，批次记录见 `docs/audit-ledger.md` 修复批次 8。

## chain-H：空态第一屏

| 场景 | 配置 | 证明什么 |
|---|---|---|
| H1 空态-三入口 | 库开、1020×660、无最近记录 | 第一屏给出「打开文件 / 打开文件夹 / 拖入提示」三条路，媒体库入口在库开时可见 |
| H2 空态-续播行 | 库关、1020×660、种一条最近记录（`base.mkv`，续播 754s） | 关库后仍有「继续上次 · base.mkv · 看到 12:34」，不依赖媒体库 |
| H3 空态-小窗 | 库关、560×470、同上种子 | 窄窗下三个按钮不换行、卡片不越界、续播行完整 |

复跑：

```powershell
pwsh -NoProfile -File .\tools\qa\run_experience_audit.ps1 -Only '^H' -OutDir "docs\evidence\mainpath-a-2026-12-16\chain-H"
```

## 本轮同时修掉的两处「证据假象」

1. **透明底存成白底**：主窗口的 QML 是透明的（黑底由后面的原生视频窗提供），`grabWindow()` 存 PNG 时背景 alpha=0，看图器一律显示白底，`tokens.glass` 卡片被白底冲成灰片。抓图路径现在先垫 `Qt::black` 再存，并把 `devicePixelRatio` 归 1（否则 200% DPI 下整屏被缩到左上四分之一）。
2. **拍到入场动画的尾巴**：固定 1800ms 抓图会撞上 `startupCover` 淡出，同一屏最亮像素只有 95/255（正常 235）。现在抓图前等 `WindowController::markStartupFaded()`，默认延迟提到 2600ms，可用 `PALUNE_SHOT_DELAY` 覆盖。

## 未覆盖（留给 D5 之后的批次）

- 「打开文件夹 → 已加入 N 项」的 toast 只有代码路径与文案，尚无抓图（需要真实目录对话框，自动化要另开一个 `--ui-open-folder` 钩子）。
- 20 种格式的拖放、三布局控制条的动作等价性（A5）、首帧计时（A4）不在本批。
- A/B/C 三布局的空态差异：本轮只拍了 A 布局，B/C 的空态卡是同一组件、未单独取证。