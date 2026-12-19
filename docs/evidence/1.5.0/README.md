# 1.5.0 取证：直播态 / 点播对照 / 空态 / 断流提示

拍摄时间：2026-12-20（本机 MS-7B54，`build-693\Release\Palune.exe`）

## 方法

```
Palune.exe --open <url> --ui-capture <png>
```

延时由 `PALUNE_SHOT_DELAY`（毫秒）控制，抓完自动退出。空态那张改用 `PALUNE_SHOT_SCREEN_DELAY` 抓整屏——窗口级 `grabWindow` 合成会把启动遮罩的残影留在图上（`setOpacity(0)` 的窗口在 Windows 上不参与合成），整屏抓才等于用户眼睛看到的东西。

## 四张图

| 文件 | 源 | 断言 |
|---|---|---|
| `live-playing.png` | Red Bull TV 直播 `https://d2e1asnsl7br7b.cloudfront.net/7782e205e72f43aeb4a48ec97f66ebbe/index.m3u8` | 进度条右侧强调色「直播」，无总时长、无「继续观看」浮层 |
| `vod-hls.png` | 点播 `https://demo.unified-streaming.com/k8s/features/stable/video/tears-of-steel/tears-of-steel.ism/.m3u8` | 同一位置显示 `00:13 / 12:14`，未被误判成直播 |
| `empty-state.png` | 无参数启动，等 9 秒 | 空态卡片干净，没有「正在准备…」残留叠字 |
| `reconnect-notice.png` | 同一条直播源 + `--ui-actions "notice:直播中断，正在重连（1/2）"`，`PALUNE_SHOT_DELAY=11000` | 画面已进直播态（`00:35` + 右侧「直播」）时，页面底部居中出现断流提示条，不遮挡控制条 |

`reconnect-notice.png` 的证明力要分开看：

- **文案与排版**由这张图证明——提示条就是用户真会看到的那一层（`Main.qml` 的 `notice` 动作渲染），文案与 `WindowController` 发出的字符串逐字一致；
- **触发时机**不由这张图证明，它由 `src/mpv/LiveRetry.h::liveRetryDecision` 的单测钉住（`tst_live_detection`：点播出错不重连、eof 不算断流、前两次重连/第三次放弃、放弃后不再绕回）；
- 真实网络抖动下的观感（提示是否一闪而过、2 秒重开是否合适）仍留在 `docs/manual-acceptance.md` §4。

视频区域是黑的属正常：画面在原生视频窗口里，`grabWindow` 只合成 QML 覆盖层——与 `live-playing.png` 同一口径。

## 为什么直播判据是「时长在长」

同一条 HLS 直播实测：`seekable=1`、`partially-seekable=0`、`duration` 从 49.88 秒持续增长到 55.99 秒。也就是说「不可 seek」这个直觉判据在 HLS 直播上不成立，唯一稳定信号是 `duration` 在增长。`seekable=0` 保留作快速通道（DASH 与部分 RTSP 源会给），`core-idle` 用来守住空态与刚打开的瞬间。

## 未取证面

- 真实网络抖动下的两次重试节奏（时机与时延），留给 `docs/manual-acceptance.md` §4。
- 时移窗口型源（`duration` 恒定、可回看）被判成点播，属已知限制，见 `docs/release-notes/1.5.0.md`。