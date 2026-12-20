# 设置页拆页：关联格式独立成页（2026-12-20）

方向 5（设置页阅读节奏）第一部分。改前「设为默认播放器」+ 视频/音频两串关联格式（二十来条）
都压在「通用 → 系统集成」段里，通用页四十多行：改一个启动开关要滚两屏。

## 改了什么

- 新页「文件关联」插在「通用」之后，页序 9 页：通用 / 文件关联 / 播放 / 字幕 / 音频 / 快捷键 / 媒体库 / 存储 / 关于。
- 页身份从序号改稳定 key：`pageKeys` + `pageIndex()`，8 处 `visible:` 判据全部按 key；`PALUNE_SETTINGS_PAGE` 口径同步到 0..8。
- 格式清单行定形：后缀（定宽 56）→ 当前默认（`elide`，原始 ProgID 在 tooltip）→ 右缘胶囊（定宽 84），行高 `ctrlH`、行间 `spaceS`。

## 图

| 文件 | 场景 | 看什么 |
| --- | --- | --- |
| `after-F18-associations-1020x900.png` | F18 文件关联页（1020×900） | 新页整体：默认播放器段 + 视频/音频两串清单，右缘胶囊齐边 |
| `after-F19-associations-560x470.png` | F19 文件关联页（560 窄窗） | 9 个页签一行排下；格式行不折行、按钮不被裁 |
| `after-F20-associations-scroll-560x470.png` | F20 文件关联页（先滚到底再切页） | 换页回顶：切过来仍从「设为默认播放器」开始 |
| `after-F1-general-1020x660.png` | F1 通用页（1020×660） | 通用页瘦身：外观 → 媒体库 → 系统集成（只剩媒体控制一行）→ 紧凑模式 |
| `after-Q1-general-integration-1020x900.png` | Q1 通用页系统集成段（滚到 300） | 关联格式搬走后这一段只剩一行，标题仍在 |
| `after-G2-tabs-560x470.png` | G2 关库态（560 窄窗） | 媒体库关掉后页签只剩 8 项，其余页号不漂移 |
| `after-F3-general-scroll-560x470.png` | F3 通用页（先滚到底再切页） | 顺带修好的走查假绿：以前这一格永远是空白尾巴 |

## 复现

```
pwsh tools/qa/run_experience_audit.ps1 -Exe build-693\Release\Palune.exe -OutDir qa\runtime\p5-shots \
  -Only '^(F1|F3|F18|F19|F20|Q1|G2)-'
```

图来自 `--ui-capture`（QML 覆盖层截图），不同机器字体族/DPI 会让像素尺寸不同，判据看结构不看像素。