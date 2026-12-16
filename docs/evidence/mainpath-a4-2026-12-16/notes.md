# A4 首帧计时与缓冲提示（2026-12-16）

## 这轮到底改了什么

1. **根因**：不是解码慢，是 **GUI 线程上的同步 mpv 属性读写**。
   mpv 打开文件、建视频输出时独占核心锁，此时 `mpv_get_property` 会一直等锁：
   - 单次 `updateProperties` 实测阻塞 **388 ms**；
   - 整段 `poll()` 实测 **1686 ms**；
   - 事件级计时抓到 `MPV_EVENT_GET_PROPERTY_REPLY` 处理 **1.2–1.6 s**；
   - 连 `emit tracksChanged()` 都会在 mpv 建 VO 期间阻塞 **1.1–1.6 s**。
   于是「`FILE_LOADED` 0.86–0.95 s」与「遮罩 2.6–2.9 s 才淡出」之间有 1.7 s 没人解释的空档。
2. **改法（`MpvClient.h/.cpp`）**
   - 读：`mpv_observe_property` 订阅 12 个高频属性（time-pos / duration / pause / volume / mute /
     eof-reached / speed / title / paused-for-cache / cache-buffering-state / track-list / video-params），
     变更走事件；需要一次性取值时用 `mpv_get_property_async` + `MPV_EVENT_GET_PROPERTY_REPLY`。
   - 写：`mpv_set_property_async`（`MPV_FORMAT_STRING` 的 data 必须是 `char**`，传 `char*` 直接崩）。
   - 界面静默窗口：`START_FILE` 起 2.5 s 内，`tracksChanged` / `videoInfoChanged` 只记账，
     由首帧后 `releaseUiQuietWindow(300)` 合并补发，避免 QML 刷新顶到建 VO 的窗口里。
   - `video-params` / `track-list` 用 `MPV_FORMAT_NONE` 低层通知（不带数据，无内存归属问题），收到后再异步取。
3. **UI（`Main.qml`）**
   - 首帧 >1.5 s：遮罩从「正在打开视频…」升级为 **文件名 + 不确定进度条**（真进度无法预估，不画假百分比）。
   - 播放中缓冲：chip「正在缓冲…」/「正在缓冲 N%」，绑定 `player.cacheBuffering` / `bufferingPercent`；
     与续播 chip 同位置，缓冲时让位给缓冲。
4. **顺带修的**：字幕自动选择改用异步写；`setSubtitleTrack(-1)` 之后开 2.5 s 守护窗口，
   排队中的 `sid=1` 晚到会把字幕又打开一次（轨表 selected 回弹），窗口内发现仍有选中就补写 `no`（≤3 次）。

## 实测（本机 200% DPI，480p 60 s 样本，3 轮）

| 场景 | 改造前 | 改造后 |
|---|---|---|
| 有文件 firstFrame | 2656–2933 ms | **743 / 838 / 750 ms** |
| 有文件 interactive | 2656–2933 ms | 843 / 744 / 750 ms |
| 无文件 interactive | — | 835 / 931 / 1005 ms |
| 单次同步读阻塞 | 388 ms | 0（改异步） |
| 轮询整段阻塞 | 1686 ms | 0（>120 ms 看门狗无告警） |

## 证据（本目录 `chain-K/`）

- `K1-慢启动-文件名进度.png`：`PALUNE` / 正在打开视频… / `21-h264-480p-long60s.mp4` / 不确定进度条。
  遮罩用 `PALUNE_SHOT_HOLD_COVER=1` 冻住，`PALUNE_SHOT_DELAY=3400` 越过 1.5 s 阈值才抓。
- `K2-远程缓冲-百分比.png`：限速 HTTP（`tools/qa/slow_http.py`，25 KB/s）播同一样本，
  底部出现 chip「正在缓冲 2%」，控制条仍可操作。

## 取证边界（必须说清）

1. **本地文件永远不会进 `paused-for-cache`**：样本 8 MB、本地读取极快，缓冲提示在本地工况下
   根本不会触发，所以 K2 必须用限速服务器造，不能用本地样本代替。
2. `--ui-capture` 只抓 QML 覆盖层，mpv 视频区恒为黑；K2 那张图的「黑」是取证方式所致，不是画面坏了。
3. `cache-buffering-state` 是**缓存填充百分比**，不是下载进度，数字在 0→100 之间跳，
   显示为「正在缓冲 N%」是能读懂的近似，不承诺线性。
4. 首帧阈值 1500 ms 按本机 200% DPI 实测钉死，换机器/换 1080p 样本需重测（1080p 与本机远程工况未测）。

## 复现命令

```powershell
Get-Process Palune -ErrorAction SilentlyContinue | Stop-Process -Force
pwsh -NoProfile -File .\tools\qa\run_experience_audit.ps1 -Only '^K' `
  -OutDir "docs\evidence\mainpath-a4-2026-12-16\chain-K"
```

跑前把 `C:\Qt\6.8.3\msvc2022_64\bin` 前置到 PATH，并清掉 `qa\cfg-audit`。