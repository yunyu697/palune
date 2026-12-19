# 画面方向（旋转 + 镜像）取证 — 2026-12-19

适用版本：1.2.1 之后的未发布功能（画面方向第一批）。

## 一、帧级证据（旋转真的渲染了）

- `p0-probe.json`：`--p0-probe` 原始输出。三项断言全真：
  - `checks.rotation`：90 → 180 → 归一 180（−270° 输入）回读一致
  - `checks.mirror`：`vf=hflip`，镜像期间 `video-rotate` 仍为 180，复位后 `vf` 为空
  - `checks.rotationFrame`：旋转前后截图宽高互换
- `rotate-before-640x360.png` / `rotate-after-360x640.png`：同一帧旋转前/后。
  素材 640×360，旋转 90° 后截图为 360×640 —— 只回读 `video-rotate` 会被「属性写了但没渲染」骗过去。

复跑：

```
build-693\Release\Palune.exe --p0-probe --video build\qa\p0-media\sample-chapters.mkv --report qa\runtime\p0-probe-orient.json
```

## 二、界面证据（三个主题 + 窄窗）

`M1`–`M4` 来自 `tools/qa/run_experience_audit.ps1`（1440×900、2× DPR；M4 为 660×500 窄窗）：

| 文件 | 说明 |
| --- | --- |
| `M1-比例方向菜单A.png` | 主题 A：比例档位 + 「画面方向」四行，分组标题右侧无状态（原方向） |
| `M2-比例方向菜单B.png` | 主题 B：同上 |
| `M3-比例方向菜单C.png` | 主题 C：同上 |
| `M4-比例方向菜单-窄窗.png` | 660×500：弹层变高后仍完整落在窗口内，底部不压控制条、顶边不吃掉分组标题 |

复跑：

```
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Exe 'build-693\Release\Palune.exe' -OutDir 'docs\evidence\orientation-2026-12-19' -Only 'M1-|M2-|M3-|M4-' -ShotWidth 1440 -ShotHeight 900
```

## 三、未覆盖

- 镜像的**像素级**断言没有做：`hflip` 不改变画面尺寸，只能靠肉眼或逐像素比对，本轮只验到 `vf=hflip` 与 mpv 语义。
- 三布局（A/B/C 控制条）都是同一个 `AspectPopup`，没有分别取图；弹层入口由布局发 `showAspectMenu` 动作，`check_action_parity` 已覆盖登记一致性。