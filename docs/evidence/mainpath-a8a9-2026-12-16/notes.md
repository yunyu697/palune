# A8 / A9 取证说明（逐帧 · A-B 循环 · 截图）

- 日期：2026-12-16
- 对应排期：`docs/MAINPATH-1.0.md` §3 的 A8、A9
- 台账：`docs/audit-ledger.md` 修复批次 9（UI-31 ~ UI-34）
- 本机条件：MS-7B54，Windows，200% DPI，Qt 6.8.3 MSVC；**无实机可用、签名不考虑**，因此验收全部靠「应用内行为 + 落盘产物 + 像素比对」，不靠肉眼。

## 场景表（I 链，6 场景）

| 场景 | 注入动作 | 要证明什么 | 判据 |
| --- | --- | --- | --- |
| I1-AB循环-进行中 | `seekTo:12` → `abLoopCycle` → `seekTo:18` → `abLoopCycle`，等越过 B | 循环真的回卷，不只是属性写进去了 | 抓图位置回到 `00:13`（不是越过 B 的 `00:20`）；进度条有区间带 + 两端点；控制条有「A-B 循环中」chip |
| I2-AB循环-起点已设 | `seekTo:12` → `abLoopCycle` | 只设起点时不误给循环态 | 控制条无 A-B 按钮；toast 为「A-B 循环起点 00:13，再按一次设终点」 |
| I3-截图-toast | `seekTo:12` → `screenshot` | 截图真的落盘，文件名可读 | `shots/` 出现 `<影片名>-00h00m13s.png`；toast 只报文件名、且不带 `.mp4` 双扩展 |
| I4-截图目录行 | 设置 → 关于页 | 截图目录可配置且有打开出口 | 「截图目录」行同时有「选择…」「打开」，hint 与落盘口径一致 |
| I5-逐帧-一帧 | `seekTo:8` → `playPause` → `frameStepForward` → `screenshot` | 逐帧把画面推进了 1 帧 | 与 I6 落盘帧像素差异 ≥0.5% |
| I6-逐帧-三帧 | 同上，但按 3 次 `frameStepForward` | 每次按键都前进 1 帧（不是跳段、也不是不动） | 实测差异 **12.54%** |

## 复跑命令

```powershell
cd "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
$env:PATH = "C:\Qt\6.8.3\msvc2022_64\bin;" + $env:PATH
pwsh -NoProfile -File .\tools\qa\run_experience_audit.ps1 -Only '^I' -OutDir "docs\evidence\mainpath-a8a9-2026-12-16\chain-I"
```

样本 `qa/runtime/samples/21-h264-480p-long60s.mp4`（60s）由 `tools/qa/gen_samples.py --only 21-h264` 生成；12s/18s 端点必须用长样本，8s 样片会被夹到片尾。

## 取证方式的坑（写清楚，避免下次又「看着没毛病」）

1. **qml 抓图拍不到视频帧**：`grabWindow()` 只拿 QML 覆盖层，播放态视频区是纯黑，所以「画面有没有变」这类判据在 qml 图里根本不存在。
2. **系统级 `os` 抓图在这个窗口上抓的是桌面**：主窗口是透明壳 + mpv 子窗口，`PrintWindow` 拿不到子窗，最终落成一张壁纸图（本轮实测两张 `os` 图字节完全一致，都是桌面）。
3. **结论**：验证播放器内部行为时，让**播放器自己落盘**（截图动作写 PNG），再对两张帧做像素比对。脚本里 `Compare-ShotPixels` 就是干这个的，阈值 0.5%，低于阈值直接 `throw` 并退出 1。

## 未覆盖 / 已知边界

- **A-B 循环边界误差没有逐帧量化证据**：只有「5ms 轮询 + `B - 0.01` 兜底」的实现推理，以及 I1 图回到 00:13 的定性证据。要做到「误差 ≤1 帧」的硬证据，需要在 mpv 侧读 `time-pos` 采样日志（本批未做）。
- **逐帧只证明了「画面在动」**：像素差异证明每次按键都推进了画面，但没有逐帧读 `time-pos` 验证「正好 1/25 s」。依据是逐帧直接调 mpv `frame-step`、本仓不做自己的 seek 换算。
- **`[` / `]` 从倍速改为 A-B** 是按主流桌面播放器的惯例做的决定，用户尚未表态；若用户更习惯 `[`/`]` 调倍速，需要连同「倍速键位」一起回退。
- G 链（媒体库可关闭）5 张证据仍是白底旧观感，未按新抓图逻辑重拍。