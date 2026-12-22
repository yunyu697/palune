# 1.10.0 画面与声道取证（2026-12-22）

口径：`build-693\Release\Palune.exe` + `--ui-panel settings --ui-capture` 机侧抓图，DPR=2，
文件像素宽高为逻辑尺寸的两倍（1020×900 → 2040×1800，560×760 → 1120×1520）。
抓图用一次性配置目录（`PALUNE_CONFIG_DIR` 指向临时目录），不污染本机配置。

| 文件 | 页面 | 说明 |
| --- | --- | --- |
| `play-top.png` | 播放 | 页面顶部，标题行版本 `Palune 1.10.0` |
| `play-crop.png` | 播放 | 新「画面」段：裁切上/下/左/右，去色带，亮度/对比度/饱和度 |
| `play-color.png` | 播放 | 同段下半：伽马、目标色域、传输曲线；下接「播放行为」段 |
| `audio-top.png` | 音频 | 输出段：声道（14 项，hint 写明全景声高度布局本版不支持）、下混归一化 |
| `play-crop-560.png` | 播放（窄窗） | 560×760 下页签单行、裁切行不裁字、无横向溢出 |

## 复现

```powershell
$env:PALUNE_CONFIG_DIR = Join-Path $env:TEMP 'palune-shot-1100'
$env:PALUNE_SETTINGS_PAGE = '2'          # 播放页；音频页用 4
$env:PALUNE_SHOT_DELAY = '1200'
$env:PALUNE_SHOT_SETTINGS_SCROLL_AFTER = '700'   # 切页后下滚量；0 = 不回滚
.\build-693\Release\Palune.exe --ui-panel settings `
  --ui-capture 'qa\runtime\play-crop.png' --ui-size 1020x900
```

注意两个滚动变量不是一回事：`PALUNE_SHOT_SETTINGS_SCROLL` 是「滚到底再切页」（证明换页回顶），
`PALUNE_SHOT_SETTINGS_SCROLL_AFTER` 才是「切完页再滚到指定位置」（拍长页下半段）。
本次若只设前者，拍到的永远是页面顶部。

## 未覆盖

- 英文 locale 下新「画面」段 40 条译文的排版未单独拍（`check_i18n` 覆盖缺译，断行未取证）。
- 亮度/对比度/饱和度/伽马调到非 0 值后的实际画面效果未拍（需要带色彩条的素材，且属实机观感项）。
- 逐声道测试音不具备（需独立音源，不能抢当前播放实例），本版未做，见 `docs/FEATURE-GAP.md` §4。