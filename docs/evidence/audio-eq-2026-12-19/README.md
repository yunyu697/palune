# 均衡器预设 + 声道映射取证 — 2026-12-19

适用版本：1.3.0 功能线第五批「音频增强」两项（`VERSION` 已是 1.3.0，未打 tag）。

## 一、内核证据（`af` 链与 `audio-channels` 的回读）

`p0-probe.json`：`--p0-probe` 的原始输出，11 项 checks 全 `true`、`ok = true`。

| 组合 | 回读 |
| --- | --- |
| 只开低音增强（bass） | `eqReadback = lavfi=graph=%83%equalizer=f=60:t=q:w=1:g=5,equalizer=f=120:t=q:w=1:g=4,equalizer=f=300:t=q:w=1:g=-2` |
| 人声清晰（vocal）+ 归一化 | `eqPlusNormalizeReadback = lavfi=graph=%137%equalizer=f=100:t=q:w=1:g=-3,equalizer=f=300:t=q:w=1:g=-2,equalizer=f=3000:t=q:w=1:g=4,equalizer=f=6000:t=q:w=1:g=2,dynaudnorm=f=250:g=15` |
| 两个响度开关都开（回归） | `bothReadback` / `afterReloadReadback` 与上一批一致：`dynaudnorm` 在前、`acompressor` 在后 |
| 全关 | `offReadback = ""`（空串，不留空的 `lavfi=[]`） |

- `%83%` / `%137%` 是 mpv 给 lavfi 图加的长度标签，说明 mpv 真的解析了这条图，不是把字符串原样存着。
- 写进去的 `g=3.5` 被 mpv 圆整成 `g=4`、`g=-1.5` 圆整成 `g=-2`。判据只断言「频点与增益的数量、顺序、正负号」，不断言小数原样保留——回读是 mpv 的口径，不是我们写的字符串。
- **顺序**：`equalizer → dynaudnorm → acompressor`。EQ 若排在归一化之后，`dynaudnorm` 的自动增益会跟着 EQ 抬起来的频段继续压，等于自我抵消；归一化仍在压缩前（沿用上一批结论）。这条由 `MpvClient::audioFilterChain` 固定，单测 `tst_subtitle_autoselect::audioFilterChainIsStable` 盯住（今日扩了 EQ 断言：off/未知返回空、bass 三条、叠加时 `equalizer` 必须在 `dynaudnorm` 前）。

声道映射（`checks.audioChannels`）：

| 写入 | 回读 |
| --- | --- |
| `2.1` | `twoOneReadback = 2.1` |
| `7.1` | `sevenOneReadback = 7.1` |
| `mono` | `monoReadback = mono` |
| 白名单外（`quad`） | `unknownReadback = auto` |

- 之前只有 `stereo` / `5.1` 被认，其余一律回落 `auto` 但界面照样显示已选中——mpv 对错误布局是静默忽略的，界面上看不出来。现在改成白名单 `auto/mono/stereo/2.1/5.1/7.1`，白名单外回落 `auto`，回读与界面同源。
- **换片不能掉链**：`af` 是 per-file 选项，`m_audioEq` 与两个响度开关一起进 `START_FILE` / `FILE_LOADED` 的重写条件（`|| !m_audioEq.isEmpty()`），沿用「响度开了播第二部片失效」那条教训。

复跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\dual-sub.mkv --report qa\runtime\p0-probe.json
```

报告落盘有几秒延迟，命令退出后立刻读会报文件不存在，等 3–5 秒。

## 二、界面证据（设置页三档）

`shots/R1`–`R3` 来自 `tools/qa/run_experience_audit.ps1`（默认 2× DPR，`-Only '^R'`）：

| 文件 | 说明 |
| --- | --- |
| `R1-设置均衡器-宽窗.png` | 1020×900 滚到 700：「均衡器」段标题、「音色预设」行、三行说明与右侧「参数」完整，无横向裁切 |
| `R2-设置均衡器-窄窗.png` | 560×470 滚到 660：响度段与均衡器段同屏，值按钮（关闭）不被右侧裁，说明折三行仍在屏内 |
| `R3-设置均衡器-已选人声清晰.png` | 同上几何，预置 `audio.eq = "vocal"` 后值按钮显示「人声清晰」 |

R3 是本次给走查脚本新加的 `SeedSettings`（场景字段，写本场景自己的 `settings.toml`，例 `@{ 'audio.eq' = 'vocal' }`）：抓图只有一帧，靠脚本点界面留不住点选后的状态，**持久化值读回来才是可复现的选中态证据**。

滚动值同样是实测出来的：窄窗先试 1150 / 1400，两档都拍到空白（滚过了内容末尾），回到 660 才让「响度 + 均衡器」同屏（同类坑见台账 DT-1083，滚动值必须实测）。

复跑：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^R' -OutDir docs\evidence\audio-eq-2026-12-19\shots
```

## 三、未覆盖 / 已知边界

- **听感没有自动化**：本轮证的是链路写入、mpv 解析回读、设置项的持久化与显示，不是「四个预设听起来对不对」。人声是否真的更清楚、影院档低频会不会轰，得人耳在真实片源上确认；`docs/manual-acceptance.md` 已列真人项。
- **固定曲线，没有滑杆**：五档预设（关闭 / 人声清晰 / 低音增强 / 影院 / 清亮）各自是一组固定 `equalizer` 频点。十段滑杆要先有「当前曲线可见 + 重置」这套交互，属另一件事；界面上不做假滑杆，说明文字里直接写明。
- **声道布局只到 7.1**：`5.1.2` / `7.1.4` 这类 Atmos 布局未进白名单（回读会回落 `auto`），本机也无对应输出设备可验。
- **预设切换的即时听感差**：探针只验证「写进去的链被解析」，没有在播放中来回切预设做 A/B；切换走的是 `Preferences::setAudioEq → applyAudio()`，与响度开关同一条路径（那条路径上一批已验过换片重写）。