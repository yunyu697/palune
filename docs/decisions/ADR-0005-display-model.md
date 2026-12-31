# ADR-0005 显示模型：表面该不该在，只问一份纯函数

- 状态：已采纳（4.9.0 T-120）
- 上下文：面板位 `prefs.queuePinned` / `Main.queueDockOpen` / `uiState.overlayName` / 遗留 `overlayPanel` 多处各自为政；空态卡、两条 chrome 带、窗控三键、自动隐藏计时器与队列按钮点亮位在壳层与两套布局里各写一遍，出现「队列开着空态卡消失」「开关开着但面板已收起时点一下只翻开关」这类互相矛盾的表现。

## 决定

1. 唯一面板状态位是 `Main.overlayPanel`（取值 `""` / `library` / `settings` / `queue`），`panelName` 为归一化只读派生；`uiState.overlayName` 只由它同步写入，布局与壳层不再直接写另一个位。`queueDockOpen` 降级为 `panelName === "queue"` 的只读派生，保留给 C++ 探针读取。
2. 所有「表面该不该在」的规则集中在 `qml/components/ShowModel.js`，输入只三类：`panel`、`hasFile`、`paused`；输出为布尔。布局的 `visible`、计时器 `running`、按钮 `active` 与点击意图只消费函数结果，不复制规则。
3. 优先级：覆盖面板（媒体库 / 设置）> 队列侧栏 > 迷你模式 > 普通播放。覆盖面板让 chrome 整套退出并隐藏空态卡；队列是侧栏，只让位，不退出 chrome、不隐藏空态卡、不阻断自动隐藏。
4. 队列按钮表现与意图分开：点亮位 = 面板在屏幕上或自动显示开关开着；点击意图 = 屏幕上有队列就收起并关开关，否则打开并显示，不再分出「只翻开关、面板不开」的一拍。
5. 文件形态按尺寸判定，不按主题名判定；已删除主题的分支（`bMode`、`railMode`）不留死代码。
6. 次级行内动作（队列行上移/下移/移除、最近条目 ×）统一采用悬停揭示：鼠标悬停显示，键盘焦点行同样显示；右键菜单与快捷键始终保留为第二条入口，主操作不得只靠悬停才出现。设置形态按窗体尺寸判定（`narrow` 看宽/高断点，三栏看宽度），不再按主题 C 固定右下角弹出卡。

## 影响

- 新增或调整显示规则只改 `ShowModel.js` 并补 `tests/unit/tst_showmodel.cpp`，布局不再各自绑定旧的聚合位（如 `uiState.overlayOpen`）。
- 门禁 `check_queue_dock.py`、`check_library_sheet.py` 断言的是 `ShowModel` 调用形态；改判据前先跑会红验证。

## 依据

`qml/components/ShowModel.js`、`qml/Main.qml`、`qml/layouts/LayoutA/LayoutA.qml`、`qml/layouts/LayoutC/LayoutC.qml`、`tests/unit/tst_showmodel.cpp`。
