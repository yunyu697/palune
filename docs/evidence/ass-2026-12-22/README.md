# ASS 渲染取证（2026-12-22，1.9.1）

## 这一组图证明什么

- `ass-follow-basic.png`：`sub-ass-override=no`（跟随文件）下，**ASS 自带样式与排版真的生效**——
  `\pos` 决定行位置、`\c` 红色行、`\blur`+`\3c` 描边色、`\fad`+`\t` 动画都按文件渲染；
  不是「被我们的字幕样式盖住」，也不是「退化成纯文本」。
- `ass-follow-full.png`：把 `sub-ass-vsfilter-color-compat` 从 `basic` 改成 `full` 后同一帧。
  与本图 `ass-follow-basic.png` **字节完全一致**（MD5 `0BB1B0B7…`，187,607 B）：
  这条选项只影响 VSFilter 颜色矩阵换算，彩色条样片落在换算区间外，没有可见差异。
  换言之——写进去了、回读是 `full`，但**本样片不能用来证明颜色差异**，要证明得用真实广色域片源。
- `ass-strip.png`：`sub-ass-override=strip` 下样式与位置一起丢掉，只剩四行文字堆在底部。
  这是三档语义里唯一有强视觉差异的一档，用来证明 `strip` 真的不是 `no`。

## 怎么复现

```powershell
# 1) 用 libmpv 直接渲染（截图走 mpv 自己的 screenshot-to-file，带 subtitles）
python qa\runtime\ass\ass_shot.py build-693\Release\libmpv-2.dll qa\runtime\ass build\qa\p0-media\base.mkv

# 2) 顺带核对这版 mpv 到底有哪些 ASS 选项、可选值是什么
python qa\runtime\mpvopt.py build-693\Release\libmpv-2.dll
```

## 实测结论（mpv v0.42.0-3-g902818753）

| 选项 | 现状 |
| --- | --- |
| `sub-ass-vsfilter-blur-compat` | **已被上游移除**（0.38 起），写入报 `property not found`，`option-info` 也查不到 |
| `sub-ass-vsfilter-color-compat` | 保留，`Choice` 枚举实测为 `no / basic / full / force-601`，默认 `basic` |
| `sub-ass-override` | 枚举 `no / yes / scale / force / strip`，**默认值是 `scale`**（只缩放、不改样式）；写 `force` 回读 `force`。Palune 的默认档显式写 `no`（跟随文件），不依赖 mpv 默认值 |

所以 1.9.1 只暴露颜色换算四档，不做「模糊近似」开关（那个开关在这版 mpv 上必然点了没反应）。