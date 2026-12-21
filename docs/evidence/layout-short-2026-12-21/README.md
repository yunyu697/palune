# 矮窗形态取证（1.8.0，2026-12-21）

判据来源：`docs/DESIGN-SYSTEM.md` §8「窗口矮（1.8.0）」+ §13.3 `P-01`；走查场景：`tools/qa/run_experience_audit.ps1` 的 **U 链**（8 格）。

所有图都是 `build-693\Release\Palune.exe` 的 `--ui-capture` 真实窗口截图（2× DPR，文件为逻辑尺寸 ×2 像素），样本 `qa\runtime\samples\21-h264-480p-long60s.mp4`，隔离配置目录 `qa\cfg-audit`。

## 文件

| 文件 | 说明 |
|---|---|
| `after-{A,B,C}-660x560.png` | 对照：窗口高 560（≥ `bpShort` 520），chrome 不压档 |
| `after-{A,B,C}-660x519.png` | 矮窗：窗口高 519（< 520），chrome 压一档 |
| `after-B-660x420.png` | 极矮：B 检查器四项技术信息并 2×2 两行、不裁切 |
| `after-A-lib-660x519.png` | 矮窗 + 悬浮媒体库：卡片底在控制条上沿之上 |
| `before-{A,B,C}-660x{500,420}.png` | 改动前基线（本轮开工前拍，`qa\runtime\b18-baseline\` 原件） |

**基线口径差异（必读）**：`before-*` 是在本轮动手前拍的，尺寸 660×500 / 660×420，且当时配置里 `[library] enabled` 为关，所以 B 的顶栏只看到一枚面板入口。`after-*` 走 U 链、库已开（两枚入口），尺寸取 660×560 / 660×519 以便成对卡在 520 断点两侧。**对比只看 chrome 高度与内容让位**，不看入口数量——入口数在 1.7.1 就已定稿（见 `D23`/`D24`）。

## 像素量测（底部 chrome 亮带高度，逻辑像素）

| 主题 | 对照（560） | 矮窗（519） | 令牌口径 |
|---|---|---|---|
| A | 84 | 62 | `transportHeight` 86 → `compactBarH` 64 |
| B | 85（技术条 34 + 控制条 52） | 44 | `controlBarB` 52 → `controlBarBCompact` 44；技术条 `visible: !denseChrome` |
| C | 60 | 42 | `capsuleHeight` 62 → `compactCapsuleH` 44；底距 `space3XL` 24 → `spaceL` 12 |

量测值比令牌小 2px 是圆角边缘的亮像素阈值所致（`tools` 侧脚本一次性使用，未入仓）。

## 改前缺陷（基线实测）

- B 660×500：顶栏 36 + 技术条 34 + 控制条 52 = 122px，占窗口高 24%，舞台只剩 378。
- B 660×420：检查器内容被裁到「速度 1x」半行。
- A 660×420 / 660×500：悬浮媒体库卡片底压进控制条 24～46px（卡片高度用的是与 chrome 无关的固定 96）。