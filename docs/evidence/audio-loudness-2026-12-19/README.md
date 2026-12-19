# 响度处理（音量归一化 + 夜间模式）取证 — 2026-12-19

适用版本：1.3.0 功能线第三批「音频体验」第二项（`VERSION` 已是 1.3.0，未打 tag）。

## 一、内核证据（`af` 链真的被 mpv 认下来了）

`p0-probe-loudness.json`：`--p0-probe` 的原始输出。四组合各写一次 `af` 并回读，断言看的是 **mpv 解析后的回读**，不是我们写进去的字符串。

| 组合 | 回读（`audioFilters.*Readback`） |
| --- | --- |
| 只开归一化 | `lavfi=graph=%21%dynaudnorm=f=250:g=15` |
| 只开夜间模式 | `lavfi=graph=%66%acompressor=threshold=-24dB:ratio=3:attack=20:release=400:makeup=2` |
| 两个都开 | `lavfi=graph=%88%dynaudnorm=f=250:g=15,acompressor=threshold=-24dB:ratio=3:attack=20:release=400:makeup=2` |
| 都关 | 空串 |
| 两个都开后重开同一文件（`afterReloadReadback`） | `lavfi=graph=%88%dynaudnorm=...,acompressor=...`（与都开时一致） |

- 回读里的 `%21%` / `%66%` / `%88%` 是 mpv 给 lavfi 图加的长度标签，不是我们写的；出现它们说明 mpv 真的走完了 lavfi 桥接解析，而不是把字符串原样存着。
- 判据：只开归一化时必须含 `dynaudnorm` 且不含 `acompressor`；只开夜间模式时反之；两个都开时必须**先** `dynaudnorm` **后** `acompressor`；都关时回读必须为空串（不能留一个空的 `lavfi=[]`）。
- `checks.audioFilters = true`，同一份报告里其余九项同批为 `true`，`ok = true`。

为什么顺序固定：先压缩会把本来响度不一的素材压成更乱的对比；先拉平整体响度、再削峰，夜间模式才是真的「压爆炸、抬对白」。这条顺序由 `MpvClient::audioFilterChain` 决定，并有单测 `tst_subtitle_autoselect::audioFilterChainIsStable` 盯住。

**换文件不能掉链**：`af` 和 `vf` 一样是 mpv 的 per-file 选项，换片会被清空。所以 `MpvClient` 自己记住两个开关，在 `START_FILE` 与 `FILE_LOADED` 各重写一次链（`writeAudioFilterChain()`，值没变就不重复写）。探针为此加了一步：两个都开 → 重新 `openFile` 同一份样本 → 等加载完成再读 `af`，`afterReloadReadback` 仍是完整两条。没有这一步，「开了归一化播到第二部片失效」这种缺陷是抓不到的——单文件探针一路绿。

复跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\dual-sub.mkv --report qa\runtime\p0-probe-audiofilters.json
```

报告落盘有几秒延迟，命令退出后立刻读会报文件不存在，等 3–5 秒。

## 二、界面证据（设置页两档）

`shots/P1`、`shots/P2` 来自 `tools/qa/run_experience_audit.ps1`（默认 2× DPR）：

| 文件 | 说明 |
| --- | --- |
| `P1-设置响度段-宽窗.png` | 1020×900 滚到 520：「响度」段两个开关，说明都单行不折行，右侧「参数」列对齐上一行的同一列 |
| `P2-设置响度段-窄窗.png` | 560×470 滚到 660：两行都在屏内，说明各折两行、开关没被右侧裁掉，段标题与上一段之间留了分隔线 |

窄窗滚动值不是随手写的：本轮先试 760，`音量归一化` 被顶出视口只剩 `夜间模式`，改 660 后两行齐全（同类坑见台账 DT-1083，滚动值必须实测）。

复跑：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^P1' -OutDir 'docs\evidence\audio-loudness-2026-12-19\shots'
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^P2' -OutDir 'docs\evidence\audio-loudness-2026-12-19\shots'
```

## 三、未覆盖 / 已知边界

- **「听起来对不对」没自动化**：本轮证的是链路写入与解析，不是音质。归一化抬升极安静段、夜间模式压低突发声，都需要人耳在真实片源上确认；`docs/manual-acceptance.md` 已列真人项（含「同一段爆炸声开/关夜间模式的音量差」与「安静对白是否被抬到听得清」）。
- **两个开关共用一条 `af` 链**：任何新滤波器（均衡器、声道映射）都必须走 `audioFilterChain` 一起拼，不能各自写 `af`——后写的那次会把前一次整条覆盖。这条约束写进了 `MpvClient.h` 的注释。
- **参数是固定档位**：归一化固定 `f=250:g=15`，夜间模式固定 `threshold=-24dB / ratio=3 / attack=20 / release=400 / makeup=2`，没有暴露强度滑杆。要做「轻/中/强」三档得先把三组参数的听感差测出来，不在本批。
- **不做频谱侧信息**：`dynaudnorm` 是宽频整体归一化，不做响度门限（EBU R128）。要按节目响度标准对齐得换 `loudnorm`，那是另一套（两遍扫描 + 目标 LUFS），本轮没碰。
- **开关状态图只拍了默认关**：开态外观与「音频直通」开关是同一个 `SettingSwitch` 组件，不重复取证。