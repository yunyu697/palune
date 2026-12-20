# 动效归一（2026-12-20，UI 打磨方向 3）

对应 `docs/DESIGN-SYSTEM.md` §6 / §11.1g、`CHANGELOG.md` `[未发布]`、`docs/HANDOFF.md` §0。

## 为什么这里没有截图

本轮改的是**时长与曲线**，终态画面与改前逐像素相同（同一元素、同一位置、同一颜色）。
截图只能证明「没画坏」，证明不了「时长归一」；真正能判的是门禁与自测，因此证据是两份日志：

| 文件 | 内容 |
| --- | --- |
| `gate-before.txt` | 用**新增判据**扫 `HEAD`（动效归一前的 QML）：15 条红，逐条列出文件:行号 |
| `gate-after.txt` | 同一判据扫工作区：self-test 8/8 + 30 文件 169 令牌 + OK |

`gate-before.txt` 的复现方式（不切工作区、不改代码，直接读 git 对象）：

```powershell
# qa\runtime 下建一个脚本，import tools\ci\check_design_tokens 的 line_hits，
# 对 `git show HEAD:<file>` 的每一行跑一遍（跳过 qml/tokens/Tokens.qml 本身）
$py qa\runtime\_motion_before.py   # 输出即 gate-before.txt 的后半段
```

先见红（15）再修绿（0）是本轮的验收口径：判据与代码同批上线时，若只看到绿，无法区分「改对了」与「判据根本没命中」。

## 对象 → 选择器 → 出处

| 对象 | 改前 | 改后 | 出处 |
| --- | --- | --- | --- |
| 媒体库海报淡入 | `duration: 150; Easing.OutQuad` | `durationFast` + `easingStandard` | `qml/LibraryPanel.qml:1011`–`1015`（原 `:1012`） |
| 媒体库骨架脉冲 | `900` ×2 + `InOutQuad` | `durationPulse` + `easingPulse` | `qml/LibraryPanel.qml:1035`–`1049`（原 `:1035`/`:1036`） |
| 启动遮罩状态行淡入 | `duration: 120`（无 easing） | `durationFast` + `easingStandard` | `qml/Main.qml:964`–`966` |
| 启动遮罩横扫条 | `duration: 1100`（默认 linear） | `durationSweep` + `easingSweep` | `qml/Main.qml:1008`–`1014`（原 `:1009`） |
| 启动遮罩淡出 | `from: 1; to: 0; duration: 130` | `durationFast` + `easingStandard` | `qml/Main.qml:1040`–`1043`（原 `:1041`） |
| 设置页扫描进度填充 | `duration: 200; OutQuad` | `durationNormal` + `easingStandard` | `qml/SettingsPanel.qml:2436`–`2442`（原 `:2437`） |
| 设置页未知进度脉冲 | `900` ×2 + `InOutQuad` | `durationPulse` + `easingPulse` | `qml/SettingsPanel.qml:2452`–`2470`（原 `:2455`/`:2461`） |
| 图标按钮透明度 | 只有 `durationFast`，无曲线（linear） | 补 `easingStandard` | `qml/components/IconButton.qml:64`–`66` |
| 开关滑块位移 | `easing: tokens.easingStandard`（对象赋值） | `easing.type:` 显式写法 | `qml/components/SettingSwitch.qml:33`–`36` |
| 令牌本体 | 3 时长 + 1 曲线 | +`durationPulse` / `durationSweep` / `easingPulse` / `easingSweep` | `qml/tokens/Tokens.qml:202`–`215` |
| 判据 | 无 | `line_hits()` + D11/D12 + `--self-test` | `tools/ci/check_design_tokens.py` |

## 语义分档（为什么是两组而不是一条阶梯）

- **状态组**（`Fast 120` / `Normal 220` / `Slow 320`）：一次到位就停。改前的 120 / 130 / 150 是同一类动作的三次取值，误差 30ms 内不可辨，统一取 120。
- **循环组**（`Pulse 900` / `Sweep 1100`）：来回跑到用户看不见为止。这两档不能并进状态阶梯——把 900 当「慢」用在面板开合上会像卡住，把 220 用在骨架上会变成闪烁。
- 曲线同理：脉冲两端都要减速（`InOutQuad`）才在折返处不跳；横扫必须匀速（`Linear`），加缓动会读作「走走停停」。

## 验证

- `check_design_tokens.py`：self-test 8/8、30 文件 169 令牌、OK（`gate-after.txt`）。
- `check_design_tokens.py` 对 `HEAD` 复算：15 条红（`gate-before.txt`）。
- `Palune.exe --qml-check` exit 0；`ctest` 24/24；全量重链 `cmake --build build-693 --config Release` 通过。
- 七项 py 门禁全 0：`check_layers` / `check_brand_terms` / `check_hardcoded_text` / `check_i18n`（675 引用 / 783 条目）/ `check_design_tokens` / `check_action_parity` / `check_qml_imports`。
- `check_exe_deps.py --exe .\build-693\Release\Palune.exe`：16 个同目录依赖完整；`--m2-actions` exit 0。