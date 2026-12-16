# A6 字幕样式即时生效：取证笔记

对应排期 `docs/MAINPATH-1.0.md` §3 的 A6、A7；台账批次 12（UI-46 起）。

## 一、结论

1. 字幕菜单里的字号 / 描边 / 底部位置三个 stepper **在画面上真的生效**（同一帧、两套样式，像素差异 21.66%）。
2. 成立的前提是修掉一个比 A6 更严重的缺陷：**启动期 `Preferences::applyAll()` 比 mpv 实例创建早 2 ms**，所有播放器属性（硬解、缓存、音频通道、字幕样式、音量、速度）在启动时全部落空，mpv 侧悄悄 return false 不打日志。此前「设置页的样式块只是预览」的判断，根因就在这里。
3. A7 两态文案齐了：无章节「章节 0」（同按钮，压暗 0.55）+ 菜单「当前文件没有章节」；有章节「章节 3」+ 三条章节列表。

## 二、对照图（本目录）

两张都是 mpv 自己的 screenshot（`--ui-actions seekTo:8,playPause,frameStepForward,screenshot`），同一秒、同一帧：

| 文件 | 样式 | 画面 |
|---|---|---|
| `23-subs-默认样式.png` | 字号 15 / 描边 1.0 / 底部 8% | 小字、无描边、贴底 |
| `23-subs-放大样式.png` | 字号 34 / 描边 3.0 / 底部 20% | 大字、黑描边、明显上移 |

`ffmpeg -lavfi psnr` 平均 12.34 dB；走查脚本的像素判据报 **21.66%** 差异（阈值 0.5%）。
修复前同样两套样式的差异是 **0.00%**（两张 PNG 字节数完全相同）。

## 三、为什么之前一直"看不出问题"

| 环节 | 当时的假象 | 真相 |
|---|---|---|
| 日志 | `字幕样式：字号 34（sub-font-size 122）…` 打在 INFO，看着像写进了 mpv | 这行只记录**意图**；`setStringProperty()` 在 `m_initialized == false` 时直接 `return false`，什么都不做也不报错 |
| 时序 | `applyAll()` 上方注释写着"在 mpv 建好之后统一作用一次" | 实际位置在 `setVideoWindow()`（真正 create/initialize mpv 的地方）之前 2 ms |
| 走查 | L5/L6 两场景都 OK、像素判据也跑了 | 两场景只比出"0 差异"，是脚本 throw 才拦住的；如果不写这条判据，界面自检会照常通过 |

修复：`WindowController` 在 `setVideoWindow()` 之后补一次 `applyAll()`（幂等，`muted` 改成"状态不一致才 toggle"），`setStringProperty()` 在未初始化时打 debug 日志，另加 `PALUNE_SETTINGS_PROBE=1` 把真正的属性值读回来打 INFO（本机实测：`hwdec=d3d11va | cache=auto | sub-font-size=122 | sub-pos=80 | volume=100 | speed=1`）。

## 四、边界与没做的事

- `sub-ass-override` 保持 mpv 默认值（未强行改 `force`）。也就是说**带样式的 ASS 字幕（动漫/字幕组）仍会被用户样式部分覆盖**，这是 mpv 默认行为；要不要给"尊重 ASS 原样式"开关属于新设置项，1.0 冻结期不做。
- 只验了内嵌 SRT 轨（`23-subs-480p.mkv`，`-disposition:s:0 default`）。外挂字幕、ASS 轨、多行字幕未单独取证。
- 无实机测试条件（用户明示）：本机 200% DPI、1440×900 抓图。