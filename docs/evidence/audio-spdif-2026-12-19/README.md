# 音频直通（SPDIF / HDMI）取证 — 2026-12-19

适用版本：1.3.0 功能线第三批「音频体验」第一项（`VERSION` 已是 1.3.0，未打 tag）。

## 一、内核证据（`audio-spdif` 真的写进去、也能撤回）

`p0-probe-audio.json`：`--p0-probe` 对双字幕样本（自带 AC3 音轨）的原始输出。

- `checks.audioSpdif = true`，其余八项（aspect / chapters / mirror / rotation / rotationFrame / screenshot / secondarySubtitle / subtitleStyle）同批为 `true`，`ok = true`。
- `audioSpdif.onReadback = "ac3,eac3,dts,dts-hd,truehd"`：开启后回读到的正是写进去的那五个编码。
- `audioSpdif.offReadback = "no"`：关闭后回读 `no`，不是空串也不是残留值。**关闭必须写 `"no"`**——空串在部分 mpv 版本会被当成「不设例外、保持原样」，开关看着关了实际还在直通。
- 判据（`AppController` 3c 段）：开 = 回读含 `ac3` 且含 `truehd`；关 = 回读为空或 `no`。任一侧不满足即 `audioSpdif=false` 并把回读原文写进错误串，不冒充通过。

复跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\dual-sub.mkv --report qa\runtime\p0-probe-audio.json
```

报告落盘有几秒延迟，命令退出后立刻读会报文件不存在，等 3–5 秒。

## 二、界面证据（设置页两档）

`shots/O1`、`shots/O2` 来自 `tools/qa/run_experience_audit.ps1`（默认 2× DPR）：

| 文件 | 说明 |
| --- | --- |
| `O1-设置音频页-宽窗.png` | 1020×900，音频页不滚动：音量 / 音频轨道 / 输出三段齐全，「音频直通（SPDIF / HDMI）」在「声道」与「音频延迟」之间，说明单行不折行，右侧「参数」列不被挤 |
| `O2-设置音频页-窄窗.png` | 560×470 滚到 260：直通行与三行说明完整可见，开关没被右侧裁掉，下方「音频延迟」仍在视口内 |

两档的说明文字是同一份（不按宽度改写），窄窗折三行属于正常换行，没有截断或遮挡。

复跑（分段跑，避免一次超过工具 5 分钟上限）：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^O1' -OutDir 'docs\evidence\audio-spdif-2026-12-19\shots'
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^O2' -OutDir 'docs\evidence\audio-spdif-2026-12-19\shots'
```

## 三、未覆盖 / 已知边界

- **本机没有 SPDIF / HDMI 输出设备**：自动化只能证「属性写入 + 撤回 + 回读」，证不了「功放真的点亮 Dolby Digital / DTS 灯」。后者属真人验收（`docs/manual-acceptance.md` 增补项），需要一台接功放或回音壁的机器。
- **切换时机以「下一个文件」为口径**：`audio-spdif` 运行时可写可回读（本轮已证），但当前文件正在跑的音频链是否立刻重建（而不是等下次 `loadfile`）随 mpv 版本与输出后端而异。界面 hint 直接写「切换后从下一个文件开始算」，避免用户开着片子拨开关然后怀疑没生效。
- **对模拟输出无效果**：耳机、板载声卡、普通音箱走的是解码后的 PCM，开了这项听不出区别——hint 里明确写了「别为它们打开」，功能注释也标了同样一句。
- **只开五个编码**：`ac3,eac3,dts,dts-hd,truehd`。未纳入 `aac` / `flac` / `mp3`（功放对这些的兼容性参差，直通过去反而可能无声）；要扩范围是改一个字符串的事，但需要真机验证再放。
- **没有独立开关状态展示**：设置页只有开关本身，不在播放器侧显示「当前正在直通 / 正在本机解码」。要做需要在控制条或音频信息里加一枚标记，本批不做。