# UI-12 窗口控制三键在亮画面的对比度

自检原判：窗控三键的图标用 `tokens.text`（#e8eaee），底板用 `tokens.stateRest`（#14ffffff）。深色画面上没问题，画面是白底（文档、PPT、高调素材）时图标与背景几乎同色。

## 定量

按 WCAG 相对亮度算图标与背景的对比度（需求：非文本图形 ≥ 3:1）：

| 阶段 | 底板 | 白底上的合成底色 | 图标对比度 |
| --- | --- | --- | --- |
| 改前 | `stateRest` #14ffffff | #ffffff（几乎无变化） | **1.20:1** |
| 改后 | `floatPlate` #8c000000 | #737373 | **3.94:1** |

## 改法

- `qml/tokens/Tokens.qml` 新增 `floatPlate: "#8c000000"`、`floatPlateHover: "#a6000000"`，与现有的 `stateRest/stateHover` 分开：`state*` 是深色底上的浅色高光，`floatPlate*` 是浮在画面上的深色底板。
- `qml/components/WindowButtons.qml` 三个按钮（最小化/最大化/关闭）底板改取 `floatPlate` / `floatPlateHover`；关闭按钮 hover 仍走 `dangerHover`。图标、描边、命中区不变。

## 验证

- `A1-空态启动.png`：白底空态，三键从"几乎看不见"变为清晰的深色圆底 + 浅色图标。
- `E1-主题A同态.png`、`E2-主题B同态.png`、`E3-主题C同态.png`：三皮肤同场景，主题 B 深色顶栏上底板与栏色接近，不产生额外色块感。
- 由 `tools/qa/run_experience_audit.ps1 -Only 'A1|E1|E2|E3'` 产出。

## 边界

- 只改窗控三键；播放区内的悬浮控件（如空态卡、面板按钮）不在本次范围，若后续发现同类低对比再按同一令牌处理。