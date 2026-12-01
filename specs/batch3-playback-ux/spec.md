# Batch 3：字幕默认显示 / 轨道 OSD / 截图含字幕 / 队列三布局统一

状态：待批准
关联版本：1.0.0-RC2
约束：不开前台窗口、不弹窗；自动化用隐藏桌面 / 离屏渲染（`PALUNE_MPV_NO_WID=1`、`vo=null`、`QT_QPA_PLATFORM=offscreen`）。
不在本次范围：「设为默认播放器」入口（用户仍在确认，倾向设置页显式按钮 + 写 UserChoice）——本次不改。

---

## 1. 内嵌字幕默认显示

### 现象与根因
样本 `qa/runtime/samples/13-h264-1080p-subtitle.mkv` 的内嵌 subrip 轨带 `DISPOSITION:default=0`，
mpv 不设置 `sid`，于是有 cue 也不渲染；外挂同名 SRT 走 `sub-add select` 所以正常。
当前代码只在 `Preferences::applyAll` 里设置 `sub-auto=fuzzy/no`，从未主动选轨。

### 改动
**src/mpv/MpvClient.h**
- 新增成员：`bool m_autoLoadSubtitles = true;`、`bool m_subtitleAutoSelectDone = false;`
- 新增公开静态纯函数（供回归测试）：
  `static int autoSelectSubtitleId(const QVariantList &tracks);`
  语义：已有任一 `selected=true` → 返回 0（不干预）；否则返回第一条 `id > 0` 的字幕轨 id；无 → 0。

**src/mpv/MpvClient.cpp**
- `setSubtitleAutoLoad(bool enabled)`：记录 `m_autoLoadSubtitles = enabled;` 再写 `sub-auto`。
- `handleEvents()` 的 `MPV_EVENT_START_FILE`：置 `m_trackCount = -1;`、`m_subtitleAutoSelectDone = false;`
  （换文件后必须重读轨表；相同轨道数的两个文件原先不会刷新）。
- `refreshTrackList()` 末尾（`emit tracksChanged()` 之后）：
  ```cpp
  if (!m_subtitleAutoSelectDone && m_autoLoadSubtitles && !m_subtitleTracks.isEmpty()) {
      const int id = autoSelectSubtitleId(m_subtitleTracks);
      m_subtitleAutoSelectDone = true;
      if (id > 0)
          setSubtitleTrack(id);
  }
  ```
  用户之后按 V / Shift+V 关闭字幕不会再被重新打开（每文件只自动选一次）。
- `setAudioTrack()` / `setSubtitleTrack()` 成功后置 `m_trackCount = -1;`，让下一轮 poll 重读
  `selected` 标记。否则 `cycleSubtitle` 永远读到陈旧的 selected，表现为反复选中同一条。

### 回归用例
新增 `tests/unit/tst_subtitle_autoselect.cpp`：
1. 纯逻辑（无需 mpv，必跑）：
   - 空列表 → 0；
   - `[{id:3,selected:false}]` → 3；
   - `[{id:2,selected:true},{id:3,selected:false}]` → 0；
   - `[{id:0},{id:4}]` → 4（跳过非法 id）。
2. 真机集成（缺 libmpv 时 `QSKIP`，不失败）：
   - 设 `PALUNE_MPV_NO_WID=1`、`PALUNE_MPV_VO=null`，`MpvClient::initialize()`；
   - 打开样本 13（`PALUNE_QA_SAMPLE` 覆盖，默认 `${PALUNE_SOURCE_DIR}/qa/runtime/samples/13-h264-1080p-subtitle.mkv`）；
   - `QTRY_VERIFY_WITH_TIMEOUT(有字幕轨 && 至少一条 selected, 15000)`；
   - `setSubtitleTrack(-1)` 后 `QTRY_VERIFY_WITH_TIMEOUT(无 selected, 3000)`，验证「关掉后不会再被自动打开」。

CMake：`add_executable(tst_subtitle_autoselect …)`、`add_test(NAME subtitle_autoselect …)`，
加入 `palune_deploy_dependencies` 与 `check_exe_deps` 依赖列表；
`palune_core` 增加 `PALUNE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"` 编译定义。

---

## 2. 音轨 / 字幕切换 OSD 提示

### 现象与根因
`WindowController::action("cycleAudio"/"cycleSubtitle"/"toggleSubtitle")` 只调用 `setXxxTrack`，
没有任何用户可见反馈；单轨时点了也毫无反应。

### 改动
新增 `src/ui/TrackCycler.h` / `.cpp`（加入 `palune_core`），把「下一次选哪条 + 提示什么」抽成纯函数：
```cpp
struct TrackSwitch { int trackId = -1; bool changed = false; QString notice; };
TrackSwitch cycleAudio(const QVariantList &tracks);
TrackSwitch cycleSubtitle(const QVariantList &tracks);
TrackSwitch toggleSubtitle(const QVariantList &tracks);
QString describeTrack(const QVariantMap &track); // "标题 · 语言 · 编码"，缺省 "轨道 N"
```
规则：
- 音轨为空 → `changed=false`，提示「没有音轨」；仅 1 条 → 提示「仅 1 条音轨：<desc>」；
  多条 → 选下一条（循环），提示「音轨 2/3 · <desc>」。
- 字幕为空 → 提示「没有字幕轨」；1 条时开/关切换；多条依次循环，越过最后一条 → 关闭，
  提示「字幕已关闭」。
- `toggleSubtitle`：有选中 → 关闭，提示「字幕已关闭」；否则选第一条，提示「字幕已开启：<desc>」；
  无轨 → 提示「没有字幕轨」。

`WindowController.cpp` 三个分支改为：
```cpp
const auto r = trackcycle::cycleAudio(m_player->audioTracks());
if (m_player && r.changed) m_player->setAudioTrack(r.trackId);
if (!r.notice.isEmpty()) emit uiActionRequested(QStringLiteral("notice"), r.notice);
```
（`notice` 走既有 QML toast 通道，无需新增 UI。）

### 回归用例
在 `tests/unit/tst_actions.cpp` 增加 slot `trackCyclerNotices`（或新增 `tst_track_notice`，二选一，默认放 tst_actions 减少构建目标）：
- 空音轨 → `changed==false`、notice 含「没有音轨」；
- 单音轨 → notice 含「仅 1」且含轨道描述；
- 双音轨、选中第 1 条 → trackId 为第 2 条、notice 含「2/2」；
- 双字幕、选中最后一条 → trackId==-1、notice 含「关闭」；
- toggleSubtitle 选中态 → trackId==-1。

---

## 3. 截图包含字幕

### 现象与根因
`MpvClient::screenshotToDir(dir, withSubtitles=false)` 本身支持 `subtitles` 标志，
但 App 内动作 `WindowController.cpp` 的 `screenshot` 分支调用时没传 true，用户看到的截图永远没字幕。

### 改动
- **src/window/WindowController.cpp** `screenshot` 分支：`m_player->screenshotToDir(dir, true)`。
- **src/mpv/MpvClient.h/.cpp**：抽出 `static QString screenshotFlag(bool withSubtitles);`
  返回 `"subtitles"` / `"video"`，`screenshotToDir` 内部使用它（便于断言）。

### 回归用例
`tst_subtitle_autoselect.cpp` 增加：
- `screenshotFlag(true) == "subtitles"`、`screenshotFlag(false) == "video"`；
- 真机集成部分在字幕选中后用 `screenshotToDir(QTemporaryDir, true)` 生成 PNG，
  断言文件存在且大小 > 10 KB（证明确实写出；像素级字幕比对不做，避免字体/DPI 抖动误报）。

---

## 4. 队列在 A/B/C 三布局统一入口

### 现象与根因
只有 LayoutB 右侧检查器有队列页；LayoutA / LayoutC 没有入口，右键菜单也只有「添加到队列」，
没有打开队列的地方。

### 改动
- 新增 **`qml/QueuePanel.qml`**（shell 覆盖面板，参考 `LibraryPanel.qml` 的卡片/遮罩写法）：
  - 标题「播放队列 N」；按钮：添加 / 排序 / 保存 / 载入 / 清空；
  - ListView 绑 `queue.items`，当前项高亮，悬停出现 ↑ ↓ ×；
  - 空态提示；下方「最近打开」列表（只读，点击 `win.openPath`）；
  - `signal closeRequested()`。
- **qml/Main.qml**：
  - 右键菜单在「添加到队列…」后新增「播放队列…」→ `win.action("openQueue")`；
  - 挂载 `QueuePanel { visible: root.overlayPanel === "queue"; onCloseRequested: root.closePanel() }`；
  - `onUiActionRequested` 增加 `else if (name === "openQueue") root.openPanel("queue")`。
- **qml/layouts/LayoutA/LayoutA.qml**、**LayoutC.qml**：在「媒体库」按钮旁加
  `PillButton { label: qsTr("队列"); actionId: "openQueue"; onClicked: win.action("openQueue") }`
  （A 跟随 `showSecondary` 的显隐策略；C 在非紧凑态）。
- **src/ui/ActionRegistry.cpp**：新增
  `{openQueue, 播放队列, Queue, queue, ui, Ctrl+Shift+Q}`（与 Ctrl+Shift+O 不冲突）。
- **src/app/AppController.cpp**：`--ui-panel` 支持 `queue` → `action("openQueue")`（供探针截图）。
- **CMakeLists.txt**：`qt_add_executable` 源列表加入 `qml/QueuePanel.qml`。

### 回归用例
- `tests/unit/tst_actions.cpp`：动作总数 48 → 49（两处），并自动覆盖「快捷键无冲突」与
  「每个动作可从键位反查」。
- `qml_check`（ctest 内）必须通过：新增 QML 若有属性名错误会直接失败。
- 探针：`Palune.exe --ui-panel queue --ui-capture qa/runtime/queue-A.png`（A/C 各一张），
  断言 PNG 非空且尺寸等于窗口（人工/脚本核对面板出现）。

---

## 验证步骤（全部必须给出退出码）
1. 构建：`& <cmake from build/CMakeCache.txt> --build build --config Release --parallel 4`
2. `ctest --test-dir build -C Release -E "^media$" --output-on-failure`
   期望：14 个既有 + 1 个新增全部通过（version/manifest/settings/theme/core/actions/playqueue/
   adapter_live/preferences/media_server/single_instance/file_associations/subtitle_autoselect/qml_check）。
3. 门禁：
   `python tools/ci/check_layers.py`、`check_hardcoded_text.py`、`check_i18n.py`、
   `check_design_tokens.py`、`check_brand_terms.py`、`tools/version/check_version.py`、
   `pwsh tools/release/check_qml.ps1 -OutFile qa/runtime/qmllint.txt`、
   `python tools/ci/check_exe_deps.py --root build\Release`
4. 真机探针（隐藏桌面）：样本 13 跑 `--pq-probe --pq-seconds 8 --pq-shot … --pq-shot-subtitles`，
   报告需 `verdict=PASS` 且 `screenshot` 非空。

## 1 小时压测结论（独立于上述改动）
后台任务 `ebqlmyostc` 正在跑（每分钟增量写 `qa/runtime/soak-60min.json`）。跑满后出结论：
- 内存：RSS 曲线斜率（MB/h）与首尾差；
- 掉帧：`frame-drop-count` 是否随时间增长；
- mistimed：`mistimed-frame-count` 是否增长；
- 明确注明：隐藏桌面的呈现掉帧数字不作为最终结论，只作趋势参考。

## 需要的批准
批准本 spec 后按 `tasks.md` 顺序执行；第 4 项若要求 A/C 按钮位置与设计稿不一致，
以现有「媒体库」按钮为锚点放右侧，不再另起设计。
