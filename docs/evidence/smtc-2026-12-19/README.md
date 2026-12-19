# 系统媒体控制（Windows SMTC）取证 — 2026-12-19

适用版本：1.3.0 功能线第四批「系统集成」第一项（`VERSION` 已是 1.3.0，未打 tag）。

## 一、内核证据（系统真的接管了本进程）

`smtc-probe.json`：`--smtc-probe` 的原始输出（样本 `build\qa\p0-media\dual-sub.mkv`，30 秒、自带 AC3 音轨）。

判据分两段读：

- **self**：本进程写出去的值（`ISystemMediaTransportControls` 属性 + `DisplayUpdater`）。
- **shell**：`GlobalSystemMediaTransportControlsSessionManager` 从系统侧枚举到的本进程会话 —— 这就是音量浮层/锁屏上真正显示的那一份数据，比读自己写出去的值更能证明「系统收到了」。

| 阶段 | self | shell |
| --- | --- | --- |
| 启动、未播（idle） | `attached=true`、`playbackStatus=closed`、无标题、无错误 | （不查：没有内容时系统侧本来就该没有卡片） |
| 载入后暂停 | `title=dual-sub.mkv`、`paused`、`durationSec=30.023`、`canPlay/canPause/canStop=true` | `title=dual-sub.mkv`、`paused`、`durationSec=30.023`、`canPlay=true` |
| 按下播放按钮 | — | `playing`、`canPlay=false / canPause=true`（控制位跟着状态换） |
| 关掉开关 | `enabled=false` | **会话消失**：`error=Shell 里没有本进程会话` |
| 重新打开 | `enabled=true` | 会话回来：`title=dual-sub.mkv`、`paused`、`durationSec=30.023` |

`checks` 十五项全 `true`，`ok=true`，退出码 0：

`sessionCreated`、`idleHasNoTitle`、`titleWritten`、`statePausedWritten`、`timelineWritten`、
`shellSeesSession`、`shellTitleMatches`、`shellStatePaused`、`shellTimelineVisible`、
`playButtonResumes`、`shellStatePlaying`、`pauseButtonPauses`、`seekApplies`、
`disableDropsShellSession`、`reenableRestoresShellSession`。

关键几条的测法：

- **按钮路径**：`pressForTest("play"/"pause")` 走的是 WinRT 按钮回调 **同一条** 内部路径（`handleButton`），不是另开一个「探针专用」分支；断言落到 `MpvClient::paused()` 真的翻转，以及 shell 侧 `playbackStatus` 跟着变。
- **拖进度条**：`requestSeekForTest(总时长一半)` → `mpv seek absolute+exact`，断言位置误差 < 3 秒（实测 `target=15.0115`、`position=15.011`）。
- **关开关**：不是断言「我们记了个 false」，而是断言 **shell 里查不到这个会话了** —— 系统侧真的松开了媒体键。
- **AUMID**：`app.palune.player`，与 `main.cpp` 的 `SetCurrentProcessExplicitAppUserModelID` 同一份；shell 侧就是靠它认出「这条会话是 Palune」。

复跑：

```
build-693\Release\Palune.exe --smtc-probe --video build\qa\p0-media\dual-sub.mkv --report qa\runtime\smtc-probe.json
```

## 二、界面证据（设置页两档）

`shots/Q1`、`shots/Q2` 来自 `tools/qa/run_experience_audit.ps1`（默认 2× DPR）：

| 文件 | 说明 |
| --- | --- |
| `Q1-设置系统媒体控制-宽窗.png` | 1020×900 滚到 760：「系统集成」段里「系统媒体控制」一行，说明单行、右侧「参数」与上一段同列、开关为开态 |
| `Q2-设置系统媒体控制-窄窗.png` | 560×470 滚到 1230：段标题、行、开关、说明全在屏内（560 宽下说明仍是单行，没被挤断），开关没被右侧裁掉，下一段「紧凑模式」正常接续 |

滚动值是实测出来的：先试 980（上一行被切一半当参照太乱）、再试 940（本行说明被切在视口下沿），改 1230 才让整段稳定在屏内。

复跑：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^Q1' -OutDir 'docs\evidence\smtc-2026-12-19\shots'
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^Q2' -OutDir 'docs\evidence\smtc-2026-12-19\shots'
```

## 三、为什么是 SMTC，不是 RegisterHotKey

Windows 上的媒体键由 Shell 投递给「当前 SMTC 会话」。用 `RegisterHotKey(VK_MEDIA_*)` 抢占能拿到键，但代价是：这些键从此被本进程独占，哪怕 Palune 没在播，别的播放器也收不到；同时拿不到音量浮层那张卡片。SMTC 一次解决两件事——会话建立后按键与浮层按钮都以 `ButtonPressed` 回来，控制位还能按「有没有上一集」置灰。

## 四、未覆盖 / 已知边界

- **硬件媒体键没有自动化**：`pressForTest` 证的是「按钮 → 动作」，OS 把按键投递进来那一段必须真人按键盘/耳机键。已列入 `docs/manual-acceptance.md`。
- **跨平台没有实现**：`SystemMediaControls::available()` 在非 Windows 上恒为 false，设置页那一行 `visible: win.systemMediaControlsSupported` 直接不显示，不留一个按不动的开关。Linux 走 MPRIS、macOS 走 MPNowPlayingInfoCenter，各自另算（下一轮）。
- **没有缩略图**：`DisplayUpdater.Thumbnail` 需要一张 `RandomAccessStreamReference` 指向本地文件或内存流，本轮不生成封面，浮层显示的是系统默认占位。要做得先把内嵌封面（mpv `video-params`/`metadata`）抽出来落盘。
- **副标题只在多集队列时出现**（`3 / 12`）：单文件写「1 / 1」是噪声。队列为空时系统侧只显示标题一行。
- **空闲时不主动撤会话**：`PlaybackStatus(Closed)` + 清空元数据，但 `IsEnabled` 仍为 true。Windows 不会因此抢别的播放器的键（谁在 Playing 谁拿键），但没有做「无文件 30 秒后彻底关会话」这类优化。
- **开关只拍开态**：关态与其它 `SettingSwitch` 同形，不重复取证。