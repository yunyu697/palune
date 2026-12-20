# 控制条三段解剖 + 时间码等宽（2026-12-20，UI 打磨方向 4）

对应 `docs/DESIGN-SYSTEM.md` §13.4 / §9(D13)、`CHANGELOG.md` `[未发布]`、`docs/HANDOFF.md` §0。

## 改了什么

| 对象 | 改前 | 改后 | 出处 |
| --- | --- | --- | --- |
| B 控制条元素序 | `SeekBar` 在行首，播放键在它右边 | 播放 → 后退 → 前进 → 音量 → 静音 → `SeekBar`（吃剩余宽度）→ 视图组 | `qml/layouts/LayoutB/LayoutB.qml:467`–`529` |
| C 胶囊元素序 | 播放 → 后退 → 前进 → `SeekBar` → 音量 → 静音 → 视图组 | 播放 → 后退 → 前进 → 音量 → 静音 → `SeekBar` → 视图组 | `qml/layouts/LayoutC/LayoutC.qml:91`–`156` |
| A 控制条 | 进度独占首行；第二行传输族 + 弹簧 + 视图组 | 未动（本轮基准形态） | `qml/layouts/LayoutA/LayoutA.qml` |
| B 技术信息条字体 | 3 栏 `font.family: "Consolas"`，另 3 栏默认族（同一行两种字体族） | 六栏全走 `tokens.fontMono` | `qml/layouts/LayoutB/LayoutB.qml:386`–`466` |
| 等宽族令牌 | `fontMono = "Consolas"`（mac/Linux 无此族，静默回落比例字体） | 按 `Qt.platform.os` 取 Consolas / Menlo / DejaVu Sans Mono | `qml/tokens/Tokens.qml:103`–`111` |
| 判据 | 无字体族检查 | D13（`font.family: "字面量"` 判红）+ `--self-test` 8 → 11 条 | `tools/ci/check_design_tokens.py` |

时间码本身不用改：`SeekBar` 早就在 `:48` / `:60` / `:170` 用 `tokens.fontMono`，左右标签定宽 `seekLabelW`。B 侧真正残留的是上面那 3 处硬编码与令牌只写了 Windows 一个族名。

## 证据文件

| 文件 | 内容 |
| --- | --- |
| `before-B-1440x900.png` | B 改前：时间码顶到屏幕左边缘，播放键在进度条右边 |
| `after-B-1440x900.png` | B 改后：播放键打头，音量/静音紧随，进度居中吃宽度 |
| `before-C-1440x900.png` | C 改前：音量条紧贴总时长右侧，两条滑杆读起来像时间轴断了一截又续上 |
| `after-C-1440x900.png` | C 改后：音量回到传输族，进度条独占中段 |
| `after-A-1440x900.png` | A 未动（基准）：首行进度、第二行传输族 + 弹簧 + 视图组 |
| `after-B-1100x700.png` | B 窄窗：归位后容量仍够，无裁切 |
| `gate-before.txt` | 用新增 D13 扫 `HEAD`：3 条红（B 技术条三处裸字体族） |
| `gate-after.txt` | 同一判据扫工作区：self-test 11/11 + 30 文件 169 令牌 + OK |

复现改前见红（不切工作区，直接读 git 对象）：

```powershell
# qa\runtime 下建脚本，import tools\ci\check_design_tokens 的 line_hits，
# 对 `git show HEAD:<file>` 逐行跑（跳过 qml/tokens/Tokens.qml 本身）
$py qa\runtime\_d4_before.py
```

## 三段口径（为什么不是「播放优先」或「进度优先」）

- **左段必须从播放键开始**：三皮肤里播放/暂停是唯一放大的键，位置固定才谈得上肌肉记忆。B 原来把进度条摆最左，等于每切一次皮肤就要重新找播放键。
- **音量与静音跟播放键同族**：它们改的是「声音出不出、出多大」，与走带同属传输；`TransportCapacity` 也只按整族算成本，拆成两处会出现「播放键留下、音量被收」的错位。
- **中段只允许一条滑杆**：两条滑杆相邻时，用户读到的是一条被切断的时间轴，而不是两个不同含义的控件。
- 两行变体不是例外：A 的弹簧就是「中段让位」，语义仍是左传输 / 中进度 / 右视图。

## 验证

- `check_design_tokens.py`：self-test 11/11、30 文件 169 令牌、OK（`gate-after.txt`）；对 `HEAD` 复算 3 条红（`gate-before.txt`）。
- 全量重链 `cmake --build build-693 --config Release` 通过；`ctest` 24/24；`Palune.exe --qml-check` exit 0。
- 七项 py 门禁全 0：`check_layers` / `check_brand_terms` / `check_hardcoded_text` / `check_i18n` / `check_design_tokens` / `check_action_parity`（三主题各 12 必备 + 7 可选）/ `check_qml_imports`。
- `check_exe_deps.py --exe .\build-693\Release\Palune.exe`：同目录依赖完整；`--m2-actions` exit 0。
- 抓图口径：每张图独立 `PALUNE_CONFIG_DIR`（单实例守卫按配置目录分键，同目录第二发会被当转发请求吞掉），判据是「目标 png 存在且字节数变化」而非退出码。