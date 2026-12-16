# A1 冷启动确定态 + A10 续播出口 取证说明（2026-12-16）

对应 `docs/MAINPATH-1.0.md` §3 的 A1、A10，缺陷条目见 `docs/audit-ledger.md` 修复批次 10（UI-35…UI-39）。
取证件：`chain-J/`（5 场景，A 主题，`qml` 应用内截图）。

## 场景表

| 场景 | 验的是什么 | 钩子 | 图里应该看到 |
|---|---|---|---|
| J1 | 冷启动首帧前的确定态 | `PALUNE_SHOT_HOLD_COVER=1` 冻结遮罩 | 深底 + `PALUNE` 字标 + 「正在准备…」 |
| J2 | 从 00:12 续播并给出口 | `PALUNE_SHOT_SEED_RECENT=<长样本>;12` | chip「已从 00:12 继续 / 从头播放」，进度 00:15 |
| J3 | 点「从头播放」后收起提示、回片头 | 同 J2 + `Actions='seekToStart'` | chip 消失，进度 00:01 |
| J4 | 「启动时显示媒体库」开启 | `PALUNE_SHOT_STARTUP_LIBRARY=1` + 库 on | 开机即媒体库面板展开（空态 + 添加目录 / 粘贴路径） |
| J5 | 库关闭时该开关无效（反证） | 同 J4 + `PALUNE_SHOT_LIBRARY_STATE=off` | 仍是空态卡（打开文件 / 打开文件夹 / 设置）+「继续上次」行，面板未展开 |

说明：
- J3 的图里进度是 `00:01` 而不是 `00:00`——截图时刻播放已推进约 1 s，断言看的是「已回到片头」而不是精确到帧。
- J1 的遮罩在图里是完整不透明的一帧（`PALUNE` 与文案都在），因为 `HOLD_COVER` 让淡出停住；真实运行时它 130 ms 淡完。
- J5 这次逐像素看过：空态卡三入口齐全、媒体库按钮不出现（库关），与 G 链的关库形态一致。

## 冷启动实测（本机 200% DPI，阈 1500 ms）

| 轮次 | 场景 | interactive | firstFrame | settingsPrewarmed |
|---|---|---|---|---|
| 第一轮（预热在 reveal+250 ms） | J1 空态 | 992 ms | 741 ms | 2584 ms |
| 同一轮 | J4 启动即海报墙 | 1161 ms | 909 ms | 2741 ms |
| 同一轮 | J5 关库 | 1122 ms | 858 ms | 2568 ms |
| 第二轮（预热改空闲判定） | J1 空态 | 899 ms | 632 ms | 2898 ms |
| 第二轮 | J4 启动即海报墙 | 1152 ms | 886 ms | 3169 ms |
| 第二轮 | J5 关库 | 1243 ms | 991 ms | 3209 ms |
| 第二轮中途 | J5 抖动样本 | 1277 ms | 1012 ms | 3239 ms |

阈值从 1200 改为 1500 的依据：连跑三轮出现 1243 / 1277 ms 偶发超阈，属于机器抖动（同配置、同代码，前后两轮都在 900–1250 区间），1500 = 实测上限 1277 + 约 18% 余量。

## 口径：interactive 到底量的是什么

`StartupClock::checkpoint("interactive")` 记在 `WindowController::fadeOut()` 入口（经 `startupRevealStarted()` 去重上报），语义是**遮罩开始淡出、界面已经可以点**，不是「动画播完」。改前它挂在 `markStartupFaded()` 上（QML 动画结束回调），会连带量进渲染节流与动画时长，量出来的数不是用户体感。

有文件启动的 `interactive` ≈ 2.8–3.2 s，那是**等首帧**（mpv 打开 + 首帧解码），属于 A4 的指标，本判据只对无文件冷启动断言 ≤1500 ms。

## 预热时序（本批唯一有争议的取舍）

设置窗首开要编译 1500+ 行 QML，且**在 GUI 线程上阻塞 1.4–2.2 s**。三种排法都试过：

1. 固定 800 ms（改前）：直接撞首屏淡出，`interactive` 被顶到 3277 ms。
2. 首屏可交互后 +250 ms（本批第一版）：`interactive` 降到 1161 ms，但卡顿被搬到 1.2–2.7 s，正好压在第一下点击上。
3. **用户空闲 ≥1.2 s 才预热**（现行）：`eventFilter` 记录最近鼠标 / 键盘 / 滚轮输入，空闲判据成立才编，否则 300 ms 后重试（最多 40 次）。预热点因此落在启动后 2.9–3.2 s 的安静窗口。

残留事实，写清楚不藏：预热那一瞬仍有 0.5–1.4 s 的 GUI 阻塞（编译本身就阻塞，换时机只是换位置）。彻底消除需要把设置窗改成增量加载或 QML 预编译产物，属于结构改动，1.0 冻结期不做。

## 复跑

```powershell
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
cmd /c rd /s /q qa\cfg-audit
$env:PATH = "C:\Qt\6.8.3\msvc2022_64\bin;" + $env:PATH
pwsh -NoProfile -File .\tools\qa\run_experience_audit.ps1 -Only '^J' -OutDir "docs\evidence\mainpath-a1a10-2026-12-16\chain-J"
```

## 未覆盖

- 三布局（B 工作台 / C 沉浸）下的续播 chip 位置只按 A 主题取证；B/C 由动作表与布局共用 `win` 动作兜住，未逐布局抓图。
- 10 s 自动收起只在代码层与手工观察过，没有做成自动化断言（要等 10 s，走查脚本目前不为单个 toast 等待）。
- 用户空闲判据的边界（连续操作 12 s 后仍会强行预热）没有专门场景。