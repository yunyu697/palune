# Batch 3 任务清单

执行顺序固定；每项先落实现再落回归，测试不过不进入下一项。

## T1 内嵌字幕默认显示
- [x] MpvClient.h：`m_autoLoadSubtitles` / `m_subtitleAutoSelectDone` / `static autoSelectSubtitleId`
- [x] MpvClient.cpp：`setSubtitleAutoLoad` 记录开关；START_FILE 重置 trackCount 与自动选标记
- [x] MpvClient.cpp：`refreshTrackList` 末尾自动选第一条字幕（每文件一次）
- [x] MpvClient.cpp：`setAudioTrack`/`setSubtitleTrack` 成功后 `m_trackCount = -1`
- [x] 新增 `tests/unit/tst_subtitle_autoselect.cpp`（纯逻辑 + 真机集成，缺 DLL 跳过）
- [x] CMakeLists：新测试目标、`PALUNE_SOURCE_DIR` 编译定义、部署与 check_exe_deps 列表

## T2 轨道切换 OSD
- [x] 新增 `src/ui/TrackCycler.h/.cpp`（describeTrack / cycleAudio / cycleSubtitle / toggleSubtitle）
- [x] WindowController.cpp 三个分支改用 TrackCycler 并 emit notice
- [x] CMakeLists：TrackCycler 加入 palune_core
- [x] 回归：tst_actions 增加 `trackCyclerNotices`

## T3 截图含字幕
- [x] WindowController.cpp screenshot → `screenshotToDir(dir, true)`
- [x] MpvClient 增加 `static QString screenshotFlag(bool)` 并在 screenshotToDir 使用
- [x] 回归：tst_subtitle_autoselect 断言 flag 字符串；真机 PNG 由 `--pq-probe --pq-shot-subtitles` 落盘验证（1.19 MB）

## T4 队列三布局统一入口
- [x] 新增 `qml/QueuePanel.qml`（队列 + 最近打开，closeRequested）
- [x] Main.qml：右键「播放队列…」、挂载面板、openQueue 分支
- [x] LayoutA.qml / LayoutC.qml：媒体库旁加「队列」按钮
- [x] ActionRegistry：openQueue（Ctrl+Shift+Q），tst_actions 数量 48→49
- [x] AppController：`--ui-panel queue` 映射
- [x] CMakeLists：qml/QueuePanel.qml 入源列表

## T5 构建与门禁
- [x] cmake --build build --config Release --parallel 4（BUILD_EXIT=0）
- [x] ctest -E "^media$"（14/14 通过，含 qml_check、subtitle_autoselect）
- [x] 8 项门禁脚本全绿（退出码均为 0）
- [x] 隐藏桌面探针：样本 13 pq-probe `verdict=PASS`、`sid=1`、`subtitleSelected=true`；A/C 队列面板截图已落盘

## T6 1 小时压测结论
- [x] `ebqlmyostc` 跑满 60 分钟（60 个采样，exit 0）
- [x] 结论：RSS 256.7→217.1 MB，稳定区间 215.6–220.7 MB，斜率 -322.9 MB/h（无增长）；mistimed 全程 0；掉帧口径不作结论（隐藏桌面）
