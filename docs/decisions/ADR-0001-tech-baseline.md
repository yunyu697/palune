# ADR-0001 技术基线：libmpv 动态链接 + Qt 6 QML + 混窗双窗

- 状态：已采纳（2026-12 定，4.4.0 复核仍有效）
- 上下文：需要在自己写的界面里嵌播放内核，且要能接管画面输出、HDR、字幕。

## 决定

1. 播放内核用 **libmpv 动态链接**，不用 mpv 子进程 + IPC（IPC 只保留为诊断/控制模式）。
2. 界面用 **Qt 6 + QML**，不自绘整套控件树。
3. Windows 用 **混窗**：`VideoWindow : QWidget` 把原生 HWND 交 libmpv，`OverlayWindow : QQuickView` 叠 UI。这是本项目 bug 密度最高的地方，代价已知并接受。
4. 字幕双轨：ASS 交 libass 渲染，SRT 自行排版（可控制外观与字号缩放）。
5. HDR 立场：SDR 是基线，HDR 做到"可检测、可直通、不可直通时明确降级并告知"，不做假 HDR。

## 影响

- 混窗意味着窗口形状有两个来源（Win32 区域 与 QML `radius`），必须由同一次原生调用统一裁定，QML 侧在 `windowMode` 下不许再画圆角与描边（见 ADR-0002）。
- 动态链接意味着打包必须带齐 mpv 运行库，`check_exe_deps.py` 在出包前必跑。

## 依据

评估期逐项对照（四种嵌入途径、UI 框架选型、平台可行性矩阵）见 `git show 3b78640:docs/archive/ARCHITECTURE-design-phase.md` 的方案对照段（已移出仓库，索引见 `docs/HISTORY.md`）。