# 双字幕（第二字幕轨 + 位置）取证 — 2026-12-19

适用版本：1.3.0 功能线第二批（`VERSION` 已进位到 1.3.0，未打 tag）。

## 一、内核证据（`secondary-sid` 真的写进去了）

`p0-probe-dual.json`：`--p0-probe` 对双字幕样本的原始输出。

- `checks.secondarySubtitle = true`，其余七项（aspect / chapters / mirror / rotation / rotationFrame / screenshot / subtitleStyle）同批为 `true`，`ok = true`，`version = "1.3.0"`。
- `secondary` 明细：`primaryId=1`、`secondaryId=2`，写入后 `sidReadback="2"`；默认位置 `defaultPosReadback="82.000000"`（本应用存「距底部 18%」，写进 mpv 的是 `secondary-sub-pos = 100 - 18`）；改成 30 后 `shiftedPosReadback="70.000000"`；关闭后 `afterCloseSid="no"`、`modelId=2` 说明 QML 侧模型 id 跟随。
- `dual-sub-frame-640x360.png`：探针带字幕落帧，同一帧里两条字幕同时在。探针的前置状态把 `sub-pos` 写成了 6（贴顶），所以这张图上主字幕在上、第二字幕在下；这是取证顺序造成的，不代表默认观感（默认 8% / 18% 都在底部）。
- 章节断言同时复现：该样本带三章（片头 0s / 正片 10s / 片尾 20s）。

复跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\dual-sub.mkv --report qa\runtime\p0-probe-dual.json
```

报告落盘有几秒延迟，命令退出后立刻读会报文件不存在，等 3–5 秒。

样本只有一条字幕轨时，`secondarySubtitle` 记 `false` 并在错误串写「跳过（单字幕样本）」，不冒充通过；对照跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\sample-chapters.mkv --report qa\runtime\p0-probe-orient.json
```

## 二、界面证据（三主题 + 窄窗 + 设置页）

`shots/N1`–`N7` 来自 `tools/qa/run_experience_audit.ps1`（默认 1440×900、2× DPR）：

| 文件 | 说明 |
| --- | --- |
| `N1-双字幕菜单A.png` | 主题 A：字幕菜单上半段是主字幕列表，下半段是「第二字幕」（关闭 ✓ / English） |
| `N2-双字幕菜单B.png` | 主题 B：同上，两段列表与分隔 caption 一致 |
| `N3-双字幕菜单C.png` | 主题 C：同上，胶囊控制条下弹层仍落在窗口内 |
| `N4-双字幕菜单-窄窗.png` | 660×500：两段列表都完整可见，弹层收在控制条上方，不压控制条 |
| `N5-设置字幕页-窄窗.png` | 560 窄窗：字幕页首屏（字号/颜色/字体/ASS 样式…），新增行没有挤坏上面的排版 |
| `N6-设置字幕页-窄窗下半.png` | 560 窄窗滚到 700：底部位置 8% 与第二字幕位置 18% 两行相邻，hint「默认 18%；第二字幕挂在字幕菜单里，这里只调高度」完整 |
| `N7-设置字幕页-宽窗下半.png` | 1020 宽窗滚到 800：第二字幕位置行在宽窗的样子，hint 不折行，右侧预览列不被打断 |

单字幕样本（`13-h264-1080p-subtitle.mkv`）不出现「第二字幕」段——负向对照在 A3 场景里，本轮没有重复拍。

复跑（分段跑，避免一次超过工具 5 分钟上限）：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^N[1-6]' -OutDir 'docs\evidence\secondary-sub-2026-12-19\shots'
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -Only '^N7' -OutDir 'docs\evidence\secondary-sub-2026-12-19\shots'
```

## 三、未覆盖 / 已知边界

- **没有跨会话记忆**：重启后第二字幕回到「关闭」，偏好里只持久化位置（`sub.secondaryPos`），不持久化「上次选了哪条轨」。轨号是 per-file 的，跨文件记忆本来就需要另一套映射，本轮没做。
- **第二字幕只有位置，没有独立样式**：字号/颜色/描边/延迟都走主字幕那一套（mpv 的 `secondary-*` 只提供位置与延迟，样式共用 `sub-*`）。要做独立样式得另起一套属性，不在本批范围。
- **`secondary-sub-delay` 未暴露**：目前两个字幕共用 `sub-delay`。
- **弹层里的段高是固定上限**：第二字幕列表高 42/条、上限 126（三条），轨数更多时在该段内部滚动，没有做「按轨数撑高」。
- **截图手法的边界**：`PALUNE_SHOT_SETTINGS_SCROLL_AFTER` 传超大值（如 9999）会把内容滚出视口，截到一片空白——这不是页面 bug，是本轮踩到的取证坑；N6/N7 用实测出的具体值（700 / 800）。