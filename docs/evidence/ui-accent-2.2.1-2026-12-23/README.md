# 证据：2.2.1 强调色（2026-12-23）

五张都是 `Palune.exe --ui-panel settings --ui-capture` 的原图（`QWindow::grabWindow`），
逻辑尺寸 1020×900 / 560×760，实际像素 ×2，未裁剪、未拼板。

| 文件 | 场景 | 看什么 |
|---|---|---|
| `settings-light-blue.png` | 浅色 + 蓝种子 `#7cc4e7` | 左栏选中块 `#5789a1`（3.29:1）、块上字纯黑（5.50:1）、滑杆填充同上 |
| `settings-light-green.png` | 浅色 + 绿种子 `#8fd18a` | 选中块 `#649260`（3.11:1），色相可辨 |
| `settings-light-default.png` | 浅色 + 默认（种子为空） | 逐字沿用 2.1 的 `#8a4a12`，默认观感未变 |
| `settings-dark-blue.png` | 深色 + 蓝种子 | 深色两档都原样通过（≥8:1），观感与 2.2.0 一致 |
| `settings-light-narrow-560x760.png` | 560 窄窗 + 蓝种子 | 页签一行排开不溢出，选中块仍是蓝色 |

对照结论：2.2.0 同一场景（`D:\palune-shots220\settings-light-blue-1020x900.png`）的左栏选中块是**纯黑**——
种子字符串进收敛函数后 NaN，循环落到兜底方向色。本版改为颜色令牌作入参后才真正收敛到蓝灰。

数值来源：`tools/ci/check_design_tokens.py` 的 D17 复算（8 预设 + 12 边界种子 × 深/浅），
以及截图取色（`#5789a1` vs 模型 `#5689a2`，8 位量化差 1）。

已知限制同 2.2.0：桌面级抓图拿不到 mpv 原生子窗像素，涉及播放画面的两项仍只有数值证据。