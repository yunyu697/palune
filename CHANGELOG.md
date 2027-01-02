# 变更日志

本文件面向使用者与外部协作者，按版本倒序记录**对外可见**的变更。

- 版本号规则（alpha / beta / RC）见 `docs/RELEASES.md` §11；唯一版本来源是仓库根 `VERSION`。
- 每版完整发版说明（含哈希、验签结果、已知红）见 `docs/release-notes/` 与 `docs/RELEASES.md`。
- 交接状态与待办见 `docs/HANDOFF.md`。
- **1.0.0 已于 2026-12-17 正式发布**（`releases/latest` 已接管更新主线）；缺陷修复走 `1.0.x` 补丁版。
- **1.1.0 已于 2026-12-17 发布**：1.0 之后的第一个功能版本，范围只有「播放队列改造 + 图标体系」这一批。
- **1.1.1 已于 2026-12-18 打包**（本机 NSIS + zip，tag 与 CI 三平台资产待发）：找片、字幕、续播、更新通道这一批体验改造与缺陷修复。
- **1.2.0 已于 2026-12-19 收口**：B 布局常驻层合并（134 → 88）、更新签名改多公钥、构建基线抬到 Qt 6.9.3；配置向后兼容，无迁移。
- **1.2.1 已于 2026-12-19 发布**：慢启动提示恢复 + 媒体库面板叠字修复的补丁版。
- **1.3.0 已于 2026-12-19 收口**：功能版本，五批功能——画面方向（旋转 + 镜像）、双字幕、音频体验（直通 + 响度）、系统集成（Windows 媒体控制）、音频增强（均衡器 + 声道映射）。配置向后兼容，无迁移。
- **1.4.0 已于 2026-12-20 发布**（2026-12-19 收口）：把「系统媒体控制」补齐到三平台——macOS Now Playing 与 Linux MPRIS2，语义与 Windows SMTC 对齐；`--media-controls-probe` 三平台同一份断言。配置向后兼容，无迁移。
- RC 期均以 `prerelease=true` 发布、不接管 `releases/latest`，自动更新走固定指针 release `update-rc`；**1.0.0 起由 `releases/latest` 接管主线**，`update-rc` 作为回退通道保留。
- **1.5.0 已于 2026-12-20 发布**（2026-12-20 收口）：直播流语义（直播态标签、禁用拖拽、断线自动重连）、网络地址播放入口修复、macOS 文档类型声明；空态启动遮罩不再残留。配置向后兼容，无迁移。
- **1.5.1 已于 2026-12-20 收口**：键盘可达性修复（图标按钮此前进不了 Tab 链）+ 直播断流处置判定抽成单测 + `--m2-actions` 自动化重修；另回填 FEATURE-GAP 两条已落地行。无新增功能，配置不变。
- **1.6.0 已于 2026-12-20 收口**：三项功能——循环播放（单文件 / 整个队列）、跳片头 / 片尾（手动跳 + 可配秒数）、迷你模式（同一对原生窗换壳的小窗 + 独立几何记忆）。动作表 63 → 67，配置向后兼容（新增 `playback.loop` / `playback.introSkip` / `playback.outroSkip` / `ui.mini*`，缺省值等于旧行为）。
- **1.7.0 已于 2026-12-21 发布**（当日收口）：功能版本——明暗两套配色（配色与布局正交，设置 → 通用 → 外观加「明暗」三档），浅色按「舞台是内容面」重定：舞台底色跟随明暗、有画面时黑场、窗控三键与启动遮罩按「底下压的是什么」取色。配置向后兼容（新增 `ui.appearance`，缺省 `auto` 等于旧观感），无迁移。

- **T-102（2027-01-02，待验收，4.9.1-beta1）：除控件区外整窗可拖**。`Main.qml` 底层铺满整窗的 `videoMouseArea` 在左键按下只记基线，位移超过 `QStyleHints::startDragDistance()` 后才 `win.startSystemMove()` 并撤销待触发的单击闸门；未过阈值仍走原单击/双击/右键/滚轮，控件与面板在上层先吃掉按下不会误拖，全屏不拖；标题栏 `dragStrip` 保留按下即拖与双击最大化。新增纯逻辑 `qml/components/WindowDrag.js`、单测 `tst_windowdrag`（5 项行为 + 初始化通过）与门禁 `check_window_drag.py`，已接入 CI/Release；本机 7B54 构建、`--qml-check`、全量 `ctest` 与静态门禁通过。当前 7B54 锁屏，真实鼠标拖窗手感待解锁后实机验收。
- **T-129（2027-01-02，待验收）：定位探针补首帧真正上屏与音频恢复断口**（代码 + 门禁，无产品行为改动）：`WindowController` 在 `QQuickWindow::frameSwapped` 记 `presentedFrameCount` / `lastPresentedEpochMs`；`--seek-latency-probe` 对 click/clickLong/hover/drag 在松手瞬间取上屏、渲染、音频基线，分别量 `renderFrameMs`（纹理渲染）、`firstPresentMs`（真正上屏 ≤200ms）、`audioResumeMs`（audio-pts 恢复 ≤500ms），不再用 `time-pos` 或纹理渲染冒充上屏。`check_seek_pipeline.py` S7 先见红 5 条再加判据，现全绿；本机 7B54 当前锁屏，0 次 `frameSwapped`，探针如实落 `verdict=NOT_VERIFIED` exit 2（不冒充 PASS/FAIL）：4K HEVC 12s GOP48 AAC 样片音频恢复 0–155ms、纹理渲染 38–59ms、松手续播前进 0.125–0.208s；解锁桌面后重跑同一命令补 `firstPresentMs` 样本。
- **待办清单瘦身：T-128「Windows 播放输出迁 D3D11 零拷贝」的落地读数挪到这里归档**（2027-01-02，仅文档）：TODO.md 撞到 68 KB 预算，把已完成长读数移出，TODO 留一行指针。原行正文：| T-128 | Windows 播放输出仍是 OpenGL 上传 + `d3d11va-copy` 拷贝式硬解，4K 松手仍顿 | Windows 单窗改 Qt Quick Direct3D11 RHI + libmpv D3D11 render API 零拷贝；运行日志证实 `d3d11va` / `d3d11[nv12]`；门禁 S8 守回归 | 已完成（4.9.0-beta38）：日志确认 D3D11 零拷贝管线就绪；本机无活动显示 present 被节流致正常探针 FAIL，离屏回读同一管线探针 PASS（单击松手→续播最大 163.2ms、拖动 300.1ms、播放中 273ms、暂停 275ms，含 30–40ms 读回）；S8 注入回红 1 条、还原 SHA-256 一致；正常 4K 显示实机体验待确认 |
- **待办清单瘦身：T-134「beta42 仍不跟手」的落地读数挪到这里归档**（2027-01-02，仅文档）：TODO.md 超 68 KB 预算，把已完成长读数移出，TODO 留一行指针。原行正文：4.9.0-beta44 4K HEVC 12s GOP48 探针 verdict=PASS，单击松手→起播 0.4–1.6ms/音频 0–67ms，拖动松手→起播 53–84ms/首帧 25–55ms/音频 0–93ms，落点稳定无回跳；CI/Release/macOS 三条流水线绿；已知落点最多前移一个 GOP，PALUNE_SEEK_FAST=0 可回精确档。
- **待办清单瘦身：T-135「进度条悬停缩略图显示慢」的落地读数挪到这里归档**（2027-01-02，仅文档）：TODO.md 超 68 KB 预算，照同一口径把已完成、读数长的项移出，TODO 留一行指针。原行正文：4.9.0-beta45 缩略图 worker 建独立 D3D11 设备走 libmpv 渲染 API 硬件解码缩放取帧，取帧前开 `untimed` 与 `video-latency-hacks` 且保留 `playbackRestart` 栅栏防旧帧；打开文件后后台预载并预热一次渲染管线，真实请求到达时预热立即让路；防抖 90→35ms，成功后沿移动方向预热 3 格且缓存命中更新方向；D3D11 不可用回落软件。`tst_seekthumb` 3 项通过：4K HEVC 12s GOP48 样片冷取 146ms、相邻格缓存命中 0ms、强制软件回退 240ms；硬件连续取帧定位 26–109ms + 回读 15–18ms；生成的 0–5 秒 JPG 逐张核对为对应彩条与移动线条/方块，无黑图/旧帧；`check_seek_pipeline.py`、`check_brand_terms.py`、`check_docs.py`、`--qml-check` 59 个 QML 通过。
- **待办清单瘦身：T-62「4.8.0 Release 产物与本地打包链对账」的落地读数挪到这里归档**（2027-01-01，仅文档）：TODO.md 撞到 64 KB 预算，照同一口径先挪已完成、读数长、与后续排期无关的项，TODO.md 留一行指针。原行正文：| T-62 | 4.8.0 Release 的 win exe（CI 66.0MB）与本地打包链产物（59.2MB）不是同一份，机侧取证用的是本地那份 | 同一 commit 双产物对比，或收敛成一条链 | 已完成（`tools\release\verify_release_artifact.ps1`）：根因=部署集合不同、代码同源——解包 CI 66,018,859 B 与本机 59,239,886 B 两份安装器逐文件比，**本地有发布没有 = 0 项**，发布多 33 项 / 26.55 MB 全是 Qt 自带件（32 个 `bin\translations\qt_*.qm` + `bin\opengl32sw.dll` 20,639,888 B；另有 8 个 `$PLUGINSDIR\*` 是 NSIS 引导件），libmpv/libsodium/Qt/CRT 四组哈希两边一致。脚本 SHA256SUMS 校验 → 7z 解包 → 逐文件对账，红只一种（发布缺本地已有文件）；见红自证塞假文件 `bin\ShouldNotExist.dll` → `exit=1`，对 4.8.0 资产跑绿 `exit=0`，`-SmokeShots` 用解包出来的发布产物抓 2 张图证明发的能跑；用法与红/绿判据已写进 runbook 的发布产物对账一节 |
- **待办清单瘦身：T-63「体验走查脚本空转与双字幕样本」的落地读数挪到这里归档**（2027-01-01，仅文档）：TODO.md 撞到 64 KB 预算，照同一口径先挪已完成、读数长、与后续排期无关的项，TODO.md 留一行指针。原行正文：| T-63 | 体验走查脚本长期空转：预检断言钉在已改名的绑定上 + 双字幕样本是手工一次性产物，N 链 N1–N4 三主题双字幕场景不可跑 | 一条命令铺料 + 预检能见红，N1 真出图 | 已完成：断言改钉 `visible: empty.recent.length === 0`（3.7/H3 后真身；注入 `visible: true` → `red_exit=1`，还原 sha 885645458C14）；gen_samples.py 增 24 号双字幕样本（subrip chi 默认 + eng，ffprobe 两轨在）；新增 provision_samples.ps1 一条命令铺 samples+wide-queue+lib-40（幂等，从 C:\ 调 `exit=0`，24/10/40）；同轮钉死三处漂移判据（C 抽屉底内距改钉 `anchors.bottomMargin）。N1 在发布产物上真出图 42,205 B：菜单读到 中文·SRT(默认)/英语·SRT/第二字幕 |
- **待办清单瘦身：T-28 与 T-32 两条已完成的落地读数挪到这里归档**（2026-12-30，仅文档）：`TODO.md` 撞到 57 KB 预算，我先前在 `check_docs.py` 里写过一条「下次撞线先想清楚是不是该把已完成的读数行挪进 CHANGELOG，而不是继续抬」，这次就照它办——抬预算是最省事也最没信息量的那一步。被挪的两条都是 12 月下旬完成、读数很长、与后续排期无关的项，正文原文如下，`TODO.md` 里各留一行指针。

  **T-28 队列自由（已完成 4.6.1）**：`source` 降级为来源标记——`append`/`removeAt`/`moveUp`/`moveDown`/`sortByName`/`clear` 全部去掉 `readOnly()` 早退，`readOnly()` 只供界面显示「来自媒体库」；新增 `moveTo(from,to)`（`to` 夹到 `[0,count-1]`，当前项按 path 重定位）、`removeMany`（去重 + 只留合法下标 + 降序一次删，一次 changed 一次写盘，当前项 `qBound` 与 `removeAt` 同落点）、`saveM3u`/`loadM3u`（`#EXTM3U` + `#EXTINF:-1,`，本地写绝对路径，载入按列表目录解相对路径）、`saveAny`/`loadAny`（先看 64 字节头是否 `#EXTM3U` 再退扩展名，存载对话框同序 `*.m3u8 *.m3u` → `*.json`）；`WindowController::openSeries` 让「同剧再挑一集」只 `setCurrentIndex` 不重建队列（否则刚拖好的顺序一选集就回到剧集序）；面板加多选（Ctrl 切换 / Shift 范围 / 普通点击清选）与拖拽插入线，删除选中独立成「已选 N 项 · 删除 · 取消选择」一条，避免与「清空队列」两个同款垃圾桶并排误点；单测 18 例（新增 `moveToKeepsCurrentAndOrder`/`removeManyIsAtomic`/`m3u8RoundTrip`/`m3uResolvesRelativePaths`，`sourceLocksEditingUntilAdopted` 反向改写为 `sourceStaysEditableUntilMarkCleared`），红验证把降序 `std::sort` 改升序 → `red_exit=-1073741819`（0xC0000005 越界崩溃被抓住），还原 `green_exit=0`；i18n 1094 条 / 126084 B；证据 `t28\{a,b,c}-1600-queue-select.png`（e01/e03 描边 + 多选条）与 `t28\{a,b,c}-1600-queue-drag.png`（e04 淡到 0.45 的拖动源 + 插入线落在 e02 上缘，像素核验 accent `207,160,106` 各有 2 行）。插入线两次拍不到后改向：从「ListView 外层浮层 + 内容坐标 − contentY 算 y」搬进 delegate 自身，只由 `dropTo` 决定顶/底，不再有任何一层 clip 或布局能接管它的坐标。

  **T-32 能力表与状态中心（已完成 2026-12-27）**：①半径面真身是 `qml/tokens/Tokens.qml` 不是 `SurfaceShape.h`，方向也相反——QML 出真值、生成到 C++，C++ 不再写字面量 8/18/12 改 `RadiusTokens::s/m/l`，D8 扩三判并逐条会红；②mpv 属性账本 `specs/mpv-props.tsv`（8 列 36 行）+ `tools/gen/gen_mpv_props.py` 生成 `MpvProps.inc`（X-macro 清单 + 观察 id 从 100 起，生成项与手写 `ObservedProperty` 同一枚举类型故无需 cast），`.h` 五个展开器接声明/访问器/信号/成员/枚举位，`.cpp` 三个展开器接 setter/observe/switch 分支；C11 守「手写属性都有账 / manual 行都有实现者 / 生成项不与手写项或手写 observe 撞车 / 三处消费都接线」，4 注入会红 4/4、恢复后 SHA256 一致；③生成率口径修正：原写「生成表覆盖 ≥90%」不成立——带副作用的属性（`duration` 判直播、`track-list` 刷轨表、`live`/`available` 是计算值）生成器表达不了，硬塞进去会把逻辑撕成两半，故按「全部有账 + 纯镜像标量全生成」交付。
- **待办清单瘦身：T-84「窗口圆角锯齿」的落地读数挪到这里归档**（2026-12-30，仅文档）：`TODO.md` 又撞到 60 KB 预算，同上一条一样先挪已完成、读数长、与后续排期无关的项，`TODO.md` 里留一行指针。
  **T-84 外框弧交回 DWM 合成（已完成 4.9.0-beta8）**：4.9.0-beta7 实测窗口圆角有明显锯齿。外框弧改由 DWM 合成画（Win11 只有这条路带抗锯齿），Region 只留作 Win10 兜底；面板/卡片同心链与三皮肤圆角令牌随机制一起重算，不靠补描边遮。做法：`applySurfaceShape` 改 DWM 优先 + 前置条件可判（Win11 + `WS_THICKFRAME`/`WS_CAPTION`），设置窗保留 `WS_THICKFRAME` 并接管 `WM_NCCALCSIZE`/`WM_NCPAINT`/`WM_NCACTIVATE`/`WM_NCHITTEST`；外框档 A8/B4/C8（DWM 只有 ROUND 8 / ROUNDSMALL 4），同心链随之 A/C 卡片 8→4、B→直角。门禁：单测 `tst_surface` 4 条（想要 12 也只画 8 / 无框必须回退 / 三皮肤各取档）、D8 改「外框档须与 `SystemChrome.h` 常量同值」、机侧判据 `tools/qa/capture_window_corner.ps1`（判据落在因果上：装了 Region 判硬边、没装 Region 且 DWM 偏好为 `ROUND`/`ROUNDSMALL` 判抗锯齿；角部像素读数只作旁证——它随窗面内容变，同一台机实测颜色数 25～227，卡阈值会误判，脚本先自证非黑帧、再自证裁角处压的是本应用进程的窗）。读数：三皮肤读回 A/C=`ROUND 8`、B=`ROUNDSMALL 4`，均为「无 Region，弧由合成器画」；安装包 `Palune-4.9.0-beta8-win-x64.exe` 59,252,916 B / sha256 `601513ea92b5…`，出包记录 gitCommit=`f5860c9`；`ctest` 30/30 绿（`subtitle_autoselect` 首轮并发偶发红、单跑与复跑均过）；角部像素复测（解锁后补跑，2000×1400、DPI 192）：A/C `ROUND 8`、B `ROUNDSMALL 4`，三皮肤均「无 Region」判 PASS，角部读数 11/17 行（A/C）与 6/9 行（B）边缘出现中间色、直边 0/20 行，角部原图落盘 `D:\palune-qa\t84h\`；同期发现打包缺 `opengl32sw.dll`（无硬件 OpenGL 的机器起不来），另立 T-86。
- **待办清单瘦身：T-65「控制条静置隐藏取证」的落地读数挪到这里归档**（2027-01-01，仅文档）：`TODO.md` 撞到 64 KB 预算，照同一口径先挪已完成、读数长、与后续排期无关的项，`TODO.md` 留一行指针。原行正文：**T-65 控制条「静置隐藏」三条场景（T2/T4/T6）在本机不可稳定取证（已完成 4.8.1）**：发布产物（`release-tree\bin\Palune.exe` 3,385,344 B）上逐主题配对跑——主题 A 两次（`t65-A-1` / `t65-A-2`）、主题 B（`t65-pairB`）、主题 C（`t65-pairC`）全绿，6 场景 0 未拿到截图、判据红 0；`.state.json` 读数 `blankOverlay:true / chromeVisible:false / chromeReveal:0`。首次配对跑时主题 A 判红（`chromeVisible=True chromeReveal=1`、两张对照差 0.06%），同机复跑即绿，当时迅雷 11 个进程在跑 → 负载假红，不是判据错。实现三件：`PALUNE_SHOT_PIN=pointer-away`（QML 两个热区与 C++ `cursorInChromeBand` 读同一个 token）、`PALUNE_SHOT_ALLOW_BLANK=1` 显式许可、每次抓图落 `.state.json` 旁证。
- **待办清单瘦身：T-122「设置窗按页懒加载」的落地读数挪到这里归档**（2027-01-01，仅文档）：`TODO.md` 撞到 64 KB 预算，照同一口径先挪已完成、读数长、与后续排期无关的项，`TODO.md` 留一行指针。原行正文：| T-122 | 性能治理批第二项：设置窗 10 页拆为 `qml/settings/SettingsPage*.qml` 按页懒加载（独立 Loader，首屏只加载当前页），搜索索引改为构建期生成 108 条并由 C++ 提供，页数上限改由 `pageKeys` 动态读取；同步修掉拆页后页面宿主属性自遮蔽与关于页被钳回存储页 | settingsPrewarmed 3402→2837–2881ms、settings 首开 8–10ms、qml-check 59/59、ctest 33/33、30 项静态门禁全过；10 页+窄窗截图与命令面板定位（页 8 / 滚动 114）取证通过 | 已完成（4.9.0-beta32） |
- **4.9.0-beta10（同日补）：贴窗面的圆角改回「窗口圆角本身」，控制条与右侧面板不再是直角板**（2026-12-30，T-95，代码 + 机侧取证）：上一轮把外框弧交回 DWM 之后，窗口圆角只剩 ROUND 8 / ROUNDSMALL 4 两档，而贴窗面的圆角一直算的是「窗口圆角 − 与窗缘的缝」。这条减法在缝小于圆角时成立，缝一大就塌：A 的缝就是 `spaceM` 8，减完是 0，控制条成了四角笔直的板子；B 的缝 12 比窗口圆角 4 还大，被夹成 0；队列面板卡片档 8 − 4 = 4，2 倍屏上只有 8 个设备像素，实机上读作「没画圆角」。`check_concentric.py` 当年甚至在注释里写着「缝必须小于圆角，否则内层为 0（直角板）」——把失效条件写成注释，却没有一条闸去拦。改法：贴窗缘的表面（A 顶栏、A 控制条、B 控制条、右侧队列面板两档）圆角一律取 `win.windowRadius`，缝只决定它离窗缘多远；半径等于窗口圆角不会往外鼓，内层弧始终落在窗口弧内侧，45° 方向只是缝变窄。只有**浮在画面上**的卡片与提示框（拖放提示、浮起面板）继续走 `tokens.concentric()` 做减法。门禁同步改口径（`check_concentric.py` R2/R4/R7、`check_queue_dock.py` Q3/Q3b），并做会红验证：把旧写法注入回去 → 红 5 条，还原 → 27/27 绿。机侧读数（主题 A + 队列 10 条，`--ui-capture` 2880×1800，2 倍屏）：控制条左上角逐行内缩修前恒为 2 设备像素（直边，无弧），修后 15 → 2 递降、弧跨 14 行 ≈ 8 逻辑像素；队列面板右上角修前 15 → 10（弧约 4 逻辑像素）、修后 23 → 10（弧 8 逻辑像素）。走查 `[D2-队列长列表分组] OK 13674ms`，判据红 0。配置向后兼容，无迁移。- **4.9.0-beta12（2026-12-30）：B 布局的外框圆角从 4 拉回 8，三套布局窗角统一；设置页 B 缩略图的直角一并修掉**（T-98，代码 + 机侧取证）：beta8 把外框弧交给 DWM 之后，我给 B 留的是 ROUNDSMALL（逻辑 4），想让外框也参与皮肤识别。这条理由站不住——窗角是**窗口**的属性、不是布局的属性，同一个窗口换个布局窗角就小一圈，读起来像窗口被换掉；皮肤识别本来就该由面线、控制条形态、检查器列宽承担。改法：ThemeRegistry::windowRadius 去掉 B 分支，三套统一 RadiusTokens::s（= ROUND 8），SystemChrome.h 的两档常量保留作「DWM 能画什么」的边界。设置页那条同源：B 的三块占位（顶条 / 右侧检查器 / 底条）都贴死预览卡边又都没写圆角，把预览卡自己的圆压掉，选中 B 时缩略图四角是方的；按绘制顺序分角给半径（顶条左上+右上、检查器右上、底条左下+右下）修掉，没有用 clip——Qt 的 clip 是矩形裁剪，裁不了圆角。判据反转：D8c 原为「不许三套同档」，改成「出现两个不同档位就红」，注入 B=
adiusXS 报 D8 三套主题外框档位不一致：['xs','s']、还原 27/27 绿；单测 windowRadiusIsUniformRound 断言三套都等于 kDwmCornerLogical。机侧读数（DPI 192，右上角 44×44，桌面像素）：B 形状来源 DWM偏好=ROUND 8、未装 Region，角弧 17 行、其中 11 行边缘出现中间色（65%），判 PASS（修前 ROUNDSMALL 4、弧 9 行）；A 同读数 17 / 11 / 65%——同读数就是「一样大」的直接证据。媒体库面板 B（走查 D9，2880×1800 2 倍屏，按行量右上角水平内缩）：16、11、9、7、6、5、4、3、3、2、2、1…→0，弧跨 16 设备像素 = 8 逻辑像素（beta11 同位置 7、4、3、2、1→0，约 4）。单测 30 套、静态门禁 27 项全过，D9 判据红 0。配置向后兼容，无迁移。

- **4.9.0-beta29（2026-12-31）：媒体库面板鼠标操作逻辑收口，面板整面输入拦截统一为一个组件并上门禁**（T-118，并入 T-83；代码 + 门禁 + 真实鼠标实机）：整卡 / 整行热区覆盖封面、标题、副行，悬停封面或行底色与标题同亮；左键单击直接 `activateItem`（普通条目起播、剧集组进剧集列表），右键弹行级菜单；最近项 × 仅悬停显示，点击吞事件只 `removeRecentFile`；行级菜单四项「播放 / 加入队列 / 打开所在文件夹 / 从库移除」，最近项替换末项为「从最近移除」，剧集组按整组展开；隐藏写入 `library.hiddenPaths` 持久化且不删文件。新增唯一组件 `qml/components/PanelInputShield.qml`（`MouseArea` + `Qt.AllButtons`，吞 pressed/released/clicked/doubleClicked 与 wheel，不开 hoverEnabled），媒体库卡片、队列 `dock`、`Main.qml overlayBlocker` 统一改挂，禁止退回裸整面 `MouseArea`；新增门禁 `check_panel_input_shield.py` P1/P2 与 `check_library_interaction.py` L0–L5 并登记进 `ci.yml` / `release.yml`。注入回红 5 条（只收左键、队列裸 MouseArea、热区只收左键、最近 × 常显、菜单缺打开所在文件夹）均 exit 1，还原哈希一致且复绿。实机（1600×900 逻辑 / 2× 屏）：海报标题悬停变强调色、列表整行悬停行底变深标题同亮、卡片右键四项齐全；「从库移除」后计数 40→39 且 `settings.toml` 写入 `hiddenPaths` 一条；最近项未悬停无 ×、悬停出现、点击后 `recent = []` 面板留空态且日志无开始播放；单击卡片标题区域日志出现「开始播放 … 示例影片 02.mp4」。`ctest -C Release` 32/32（含 `hiddenItemStaysHiddenAcrossReloadAndRescan`）；`check_docs` / `check_version` / `check_i18n` 与静态门禁通过；`Palune.exe --version` 输出 `Palune 4.9.0-beta29`。配置新增 `library.hiddenPaths`，向后兼容，无迁移。
- **4.9.0-beta30（2026-12-31）：界面显示模型统一，面板状态收敛，清理 12 条显示逻辑异常**（T-120，ADR-0005；代码 + 单测 + 静态门禁）：新增 `qml/components/ShowModel.js`，把表面显隐收成只吃面板 / 有片 / 暂停三个输入的纯函数；`Main.qml` 只保留 `overlayPanel` 一个写入位，`panelName` 与 `queueDockOpen` 改为只读派生；队列按钮已开即收起、关面板清临时状态，空态卡不再被队列面板隐藏；A/C 布局统一空态与暂停时不自动隐藏；全屏与恢复最小化分带写顶部/底部控制条；`IconButton` 加 `enabled`，跳片头 0 秒真正禁用；容量账本逐枚计费并退回媒体库预算；`SeekBar` 的缩略图/时间气泡/竖线统一走 `previewActive`，桶未就绪先出气泡；设置形态改按尺寸判断并删除主窗遗留 `settingsLoader`；删 `LibraryPanel` 的 B 主题残留；修 C 顶进度条 `anchors.fill` 与比例宽度冲突；队列行操作在悬停或键盘焦点行都显示。读数：`qml-check` 49/49、`tst_showmodel` 9 passed、`tst_seekscrub` 11 passed、27 项静态门禁通过、`check_docs` 通过；配置不变，无迁移。
- **4.9.0-beta31（2026-12-31）：性能治理批，启动、界面流畅、播放流畅与资源占用四项一起收**（T-121；代码 + 静态门禁 + 性能探针）：`Tokens.qml` 改 `pragma Singleton` 并经 `qml/tokens/qmldir` 注册，41 个 QML 文件去掉各自 `Tokens { id: tokens }` 实例，重复的 287 项令牌绑定不再随组件倍增；`SettingSegments` 的 `cellWidth` 改读一次性测量的 `optionWidths` 缓存，设置页加载时刷屏的 `Binding loop detected for property "cellWidth"` 归零；封面缩略图换 `mpv_command_async`，完成回执后再解码缩放写盘，不再同步等 mpv 核心锁 300–600ms；`MpvClient` 接入 `mpv_set_wakeup_callback` 事件唤醒，定时轮询 5ms → 50ms 看门狗（仅 A-B 循环激活保留 5ms）；设置窗空闲预热正在播放时不再触发。读数（同机同 15s 窗）：冷启动 2156–2214 → 1940–1998ms、qmlLoad 1722–1781 → 1576–1637ms、空闲 RSS 295 → 242MB、播放 RSS 379 → 323–329MB、15s 丢帧 14–17 → 8–13、绑定环告警 0、异步缩略图仍生成 1 张；`qml-check` 49/49、30 项静态门禁、`check_docs` / `check_version` / `check_i18n` 通过。配置不变，无迁移。
- **待办清单瘦身：T-53「控制条按观看连续性重排」的落地读数挪到这里归档**（2027-01-01，仅文档）：TODO.md 撞到 64 KB 预算，照同一口径把已完成、读数长、与后续排期无关的项挪进这里，TODO.md 留一行指针。原行正文：| T-53 | **B3** 控制条按观看连续性重排：把「跳片头 / 上一集 / 下一集」放进按钮组，把低频动作（章节 / 画面比例 / A-B 循环）收进溢出菜单，按钮组顺序按追剧动线而不是按功能分类 | 三皮肤控制条同序；跳片头与下一集各有按钮且 hover 带名称；溢出菜单含全部低频项；像素门禁加一条按钮组顺序断言 | 已完成（4.6.0）：三皮肤走带 = 播放 → −10 → +10 → 上一集 → 下一集 → 跳片头 → 音量 → ⋯ → 音轨/字幕/媒体库/队列/设置/全屏；`check_action_parity.py` 新增「三皮肤 transport 出现顺序 == `action_map.transport`」，`verify_action_order_red.py` 打乱 LayoutC 必红、还原逐字节一致；常驻成本收敛 `permanentCost`（9 枚 408px）三布局不再各写一份；`chipsActive` 让空状态带不占位；收票顺序改 speed→status→panels→tracks→volume；证据 `D:\palune-qa\b3\` 8 张（1600 三皮肤常驻/溢出 + 1100 两档） |
- **待办清单瘦身：T-130「双解码器影子内核预解码」的落地读数挪到这里归档**（2027-01-01，仅文档）：`TODO.md` 撞到 68 KB 预算，照同一口径把已完成、读数长的项挪进这里，`TODO.md` 留一行指针。原行正文：| T-130 | **松手后仍要顿一下才续播**：单内核精确 seek 必须从关键帧顺序解到目标帧，悬停/按下期间没有可用帧，松手才起算 | 双解码器影子内核在悬停/按下/拖动时后台精确预解码，松手直接切内核续播；单内核路径作兜底；门禁 S1–S9 与 `--seek-latency-probe` 悬停组守回归 | 已完成（4.9.0-beta39）：Windows D3D11 共享设备双 libmpv（active/shadow），双写设置/轨道/字幕；悬停 70ms 防抖预热、按下/拖动预热、松手就绪即切、未就绪等就绪、出错/超时回落单内核；探针日志悬停就绪后松手约 8ms 接管，预热就绪 206–531ms；门禁 S1–S9 PASS、qml-check 59/59 |
- **待办清单瘦身：T-131「进度条松手后剩余停顿收口」的落地读数挪到这里归档**（2027-01-01，仅文档）：`TODO.md` 撞到 68 KB 预算，照同一口径把已完成、读数长的项挪进这里，`TODO.md` 留一行指针。原行正文：| T-131 | beta39 后松手仍顿一下：影子内核预热等约 200ms 超时、切后 64×64 离屏纹理触发重编着色器约 160ms、松手才起音频输出 | 影子帧同尺寸离屏取走不再等超时；按住就绪即静音预滚，松手按实时位置交接立刻有声；200ms 上限；S9 与探针守回归 | 已完成（4.9.0-beta40）：720p 探针 PASS 悬停松手 1.0–16.3ms、直点最大 222.7ms、预热 88–235ms；4K HEVC 悬停最大 84.1ms、直点 251.6ms、拖动 239.8ms、预热 30–218ms、峰值 RSS 420.5MB；S9 注入回红 exit 1、还原一致；4K 正常探针仍因 present 节流 playing 833ms 一处 FAIL |
- **4.9.0-beta43（2027-01-02）：移除影子内核，定位回到单主核直接命令**（T-134）：D3D11 初始化不再创建第二个 mpv 内核，`seek()` / `pressSeek()` / `scrubTo()` 不再触发影子预热、静音预滚或切核，`prewarmSeek()` 改为空操作；门禁 S1/S9 改为锁住单主核路径，防止双内核状态机回潮。本地 Release 构建、`check_seek_pipeline.py` 与 `ctest` 33/33 通过；配置不变，无迁移。
- **4.9.0-beta42（2027-01-01）：进度条松手剩余停顿收口——影子内核按下/拖动即静音自动起播，松手不再从暂停态冷启音频与渲染**（T-133；代码 + 探针 + 静态门禁）：beta41 仍反馈松手停顿且更久，定位到切换落点是暂停态影子内核（切后冷启音频/渲染约 200ms）、快速单击松手早于预热完成、预滚 200ms 超时退回暂停态重预热三处。改法：`issueShadowPrewarm` 在 `autoPlay` 时置 `mute=1`、`pause=0` 边精确解边静音起播，记录 `m_shadowPrewarmAuto`；`pressSeek` 与 `scrubTo` 传 `autoPlay=!m_paused`，拖动路径允许预滚；预热就绪检测按按下/拖动目标匹配后直接进入静音预滚，自动起播态放宽落点判定窗至 0.35s 避免 GUI 卡顿错过 `PLAYBACK_RESTART`，暂停时立即停住影子，换目标/失败/取消/加载复位 auto 标志；预滚超时重预热保持自动起播；探针新增长按 280ms 的 `clickLong` 组，门禁 S7/S9 同步断言并完成两处注入回红与还原哈希一致。读数（同 4K HEVC GOP48 样片）：单击最大 592.2→399.0ms、拖动 695.3→416.4ms、长按最大 196.9ms、悬停 1.2ms；日志显示预热就绪时影子已在目标后 0.04–0.11s、松手与就绪同毫秒接管，冷启 200ms 消失；本机精确预热仍需 230–467ms，虚拟显示下探针 verdict 仍因 `advanceSec=0` FAIL。`ctest` 33/33、静态门禁与 `check_docs`/`check_i18n` 通过；配置不变，无迁移。
- **4.9.0-beta41（2027-01-01）：测试通道检查不到更新修好——beta 直读固定预发布指针 update-rc/latest.json，发布链自动刷新指针并匿名断言，门禁兜底**（T-132；代码 + 单测 + 工作流 + 静态门禁）：根因三处叠在一起——客户端切 beta 通道把清单地址拼成 `releases/latest/download/latest-beta.json`，预发布不接管 `releases/latest` 固定 404；发布流水线从未刷新固定指针 `update-rc/latest.json`，内容停留在 beta38；`macos-backfill.yml`/`repair-manifest.yml` 重写清单后也不回写指针。改法：`UpdateService` 区分正式/测试两个官方 feed（stable 为 `releases/latest/download/latest.json`，beta 为 `releases/download/update-rc/latest.json`），`setChannel` 只改写官方 feed、自定义 feed 不动；`release.yml` 发布 prerelease 后确保 `update-rc` 存在并 `--clobber` 上传本次 `latest.json`，匿名断言轮询 12×10s 校验指针 `version == 本次版本`；补发与清单修复工作流在预发布 tag 下同步刷新指针；新增 `tools/ci/check_update_channels.py`（禁 `latest-beta.json` 引用、锁 beta 指针地址与三份工作流的 `gh release upload update-rc`、锁指针版本断言）并接入 CI 与 Release 版本校验；设置页说明与英文翻译同步更新。另将 4.9.0-beta40 的签名清单先覆盖到服务端 `update-rc/latest.json` 热修，匿名 GET 读回 version=4.9.0-beta40、3 平台 artifacts 齐全；旧版二进制探针直连指针与旧 `latest-beta.json` 回退链均 `state=uptodate`、`availableVersion=4.9.0-beta40`。新增单测 `channelSwitchesBetweenStableAndBetaFeeds`、`customFeedIgnoresChannelRewrite`。配置不变，无迁移。
- **4.9.0-beta40（2027-01-01）：进度条松手后剩余的停顿收口——影子内核静音预滚 + 离屏取帧去掉 200ms 超时 + 同尺寸纹理避免切换重编着色器**（T-131；代码 + 探针 + 静态门禁）：beta39 后实机仍反馈松手顿一下，定位到三处：影子内核 `vo=libmpv` 解完帧没人取走，要等约 200ms 超时才就绪；切换到真实纹理时尺寸 64×64 与输出不一致，切后重建并重编着色器约 160ms；影子停在暂停帧，松手才起音频输出。改法：影子新帧由 active D3D11 渲染线程用同设备同锁取走到与输出同尺寸的离屏纹理；按住且影子就绪即静音预滚（`mute=1`、`pause=0`），松手按实时 `time-pos` 交接并恢复用户静音态切内核，预滚上限 200ms 超时回精确目标重预热；影子未接管时一律静音，加载期先初始化音频输出再暂停；悬停去抖 70→30ms 且新目标抢占旧目标；预滚越过目标时切换即完成定位。门禁 S9 增预滚/离屏取帧断言，注入 `m_shadowFramePending.exchange(false)`→`load()` 报红 1 条 exit 1、还原 SHA-256 一致。读数：720p H.264 探针 PASS，悬停松手 1.0–16.3ms（此前 71.3–134.3ms），直点最大 222.7ms（此前 188–504ms），影子预热 88–235ms；4K HEVC 24fps 12s GOP48 样片影子预热 30–218ms、悬停最大 84.1ms、直点最大 251.6ms、拖动最大 239.8ms，三组 allOk，峰值 RSS 420.5MB；4K 正常探针仍因本机 present 节流在 playing 直跳 833ms 一处 FAIL，其余汇总全过。配置不变，无迁移。
- **4.9.0-beta39（2027-01-01）：进度条松手即续播改为双解码器影子内核预解码，悬停/按下/拖动期间后台解好目标帧，松手直接切换内核**（T-130；代码 + 探针 + 静态门禁）：根因是单核精确 seek 松手才起算，4K HEVC 长 GOP 必须从关键帧顺序解到目标帧。改法：Windows D3D11 路径下建第二个 libmpv 影子内核共享同一 D3D11 设备，设置/轨道/字幕/滤镜双写；`SeekBar` 悬停 70ms 去抖触发 `seekPrewarm`，`pressSeek`/`scrubTo` 向影子单飞预热最新目标；松手若影子就绪即暂停主内核并加锁交换内核与渲染上下文续播，同一目标在飞则等就绪再切，失败/超时回落单内核精确路径；切换后原主内核退为影子继续服务下一次定位。`check_seek_pipeline.py` 扩为 S1–S9（S9 注入 `seekPrewarm` 改名报红 1 条 exit 1、还原 SHA-256 一致复绿）；`--seek-latency-probe` 增悬停组与 `hoverSummary`。4K HEVC GOP48 12s 样片：影子预热就绪 206–531ms，悬停组就绪均在松手前、松手后约 8ms 接管，落点正确；本机 640×480 present 节流致 `releaseToPlayMs` 62.5–268.2ms 与正常探针 FAIL 不代表真实性能（同 beta38）；`qml-check` 59/59、`check_action_parity.py`/`check_action_count.py` 通过；双核 4K 资源占用、真实鼠标悬停走查与 T-129 首帧上屏/音频断口探针未做。配置不变，无迁移。
- **4.9.0-beta38（2027-01-01）：Windows 视频输出迁到 Qt Quick Direct3D11 RHI + libmpv D3D11 render API 单窗零拷贝管线**（T-128；代码 + 探针 + 静态门禁）：新增 `MpvD3D11Item`，从场景图原生 D3D11 设备建 mpv render context，直接渲染进 `ID3D11Texture2D` 并经 `QRhiTexture`/`QSGTexture` 合成；`MpvClient` Windows 下固定 `gpu-api=d3d11`、默认 `hwdec=d3d11va`；`main.cpp` 强制 Direct3D11；`WindowController` Windows 分支创建新项；非 Windows 保留 OpenGL FBO。运行日志确认 `d3d11va`、`VO: [libmpv] 3840x2160 d3d11[nv12]`。本机 640×480 无活动显示下 D3D11 present 被系统节流，正常探针 FAIL 不代表真实性能；离屏回读驱动同一管线探针 PASS：单击松手→续播最大 163.2ms、拖动松手最大 300.1ms、播放中直跳最大 273ms、暂停最大 275ms（含 30–40ms 读回开销）。`check_seek_pipeline.py` 扩为 S1–S8，S8 注入 OpenGL 报红 1 条 exit 1、还原 SHA-256 一致复绿。正常 4K 显示实机 present 延迟与音频恢复断口探针（T-129）未测/待做。配置不变，无迁移。
- **4.9.0-beta37（2027-01-01）：进度条松手后不再先亮关键帧再冻住等精确帧，改为按住期预解码、松手立刻放声接续**（T-127；代码 + 探针 + 静态门禁）：根因是 beta34 两段式先 `absolute+keyframes` 给画面、松手后仍按住暂停等 `absolute+exact`（4K 2s GOP 精确段 319–511ms），读起来像卡在关键帧上。改法：按下即朝落点发一次 `absolute+exact` 并临时按住内核（不漏声、不写 m_paused），松手同落点只交还暂停不重发；`seek()` 单段精确并在命令后立刻放开拖动期暂停；播放态以 `time-pos` 到过目标并越过目标判定完成，暂停态仍按重启事件落点收束；真拖动超过 2px 才转关键帧预览。`check_seek_pipeline.py` S1–S7 改写并做会红验证；`--seek-latency-probe` 增 click/drag 两组，4K HEVC 2s GOP 实测：单击松手→续播 157.3–425.8ms（落点误差 ≤0.11s、续播前进 0.12–0.21s），拖动松手 287.0–660.6ms，播放中直跳最大 454ms、暂停最大 379ms，verdict=PASS。配置不变，无迁移。
- **4.9.0-beta36（2027-01-01）：设置页音频页五张示意图不再隐形，行间多出的大段空白随之消失**（T-126；代码 + 静态门禁 + 机侧截图）：根因是 SettingsPageAudio.qml 中五个放在 ColumnLayout 里的 Item 容器只写了 Layout.preferredHeight、缺 Layout.fillWidth: true，布局器给它们宽度 0；内部的 ChannelField / DynamicsPreview / BypassChain 按 Math.min(300, parent.width) 定宽并锚右，图形宽也变 0，但高度仍占着，画面上看不到图却留下 48–128px 空白。给五个容器补 Layout.fillWidth: true 后图形恢复 300 宽（窄窗按父宽收缩）并右对齐到控件列；	ools/ci/check_settings_geometry.py 新增 G5 扫描全部 qml/：布局内的直接 Item 子项只要依赖 parent.width、右缘锚点或水平居中，就必须声明 Layout.fillWidth/preferredWidth/minimumWidth，注入去掉音频页 Layout.fillWidth 报红 1 条 exit 1、通用页那行由 G4 报红 1 条 exit 1，还原 SHA-256 一致 exit 0；机侧 A/C 1280 与窄窗 560 截图确认五图全部可见且无溢出。配置不变，无迁移。
- **4.9.0-beta35（2027-01-01）：设置页通用页布局卡恢复两张并排显示，不再只剩一张缩小的「沉浸」卡**（T-125；代码 + 静态门禁 + 机侧截图）：根因是 qml/settings/SettingsPageGeneral.qml 里布局卡外层 Item 位于 ColumnLayout 中却只写了 Layout.preferredHeight: themeRow.height，没有 Layout.fillWidth: true，布局器给出宽度 0，cardW 被夹到 72 下限，Row 按父宽 0 居中，导致第一张「经典」卡被推到内容区左侧之外不可见。补 Layout.fillWidth: true 后两张卡各 300 宽居中并排；	ools/ci/check_settings_geometry.py 新增 G4 守该声明，注入去掉此行报红 1 条 exit 1、还原 SHA-256 一致 exit 0；机侧 A/C 主题 1280×500 设置窗截图确认两张卡与选中态均正常。配置不变，无迁移。
- **4.9.0-beta34（2027-01-01）：单击进度条不再等精确解码，4K 片源响应从 0.8–1.9s 压到 0.06–0.10s 先见关键帧再收束**（T-124；代码 + 单测/探针 + 静态门禁）：根因是单击、快捷键、拖动预览全发 bsolute+exact，4K HEVC 长 GOP 下 mpv 必须从落点前方关键帧逐帧解码到目标帧才回 PLAYBACK_RESTART（本机 d3d11va-copy 约 8ms/帧，2s GOP 0.26–0.46s、10s GOP 0.8–1.9s），而 	ime-pos 发命令后 1–24ms 就跳到目标，旧探针被假象骗过。改法：MpvClient::seek 改两段式——先 bsolute+keyframes 显示最近关键帧，期间临时按住内核（playing 时写 mpv pause=1、不改界面 m_paused），PLAYBACK_RESTART 回来后切 bsolute+exact 收束，精确帧到位才 inishFinalSeek 恢复播放，两段各有看门狗（800ms / 4000ms）；拖动预览 issueScrubSeek 只发 bsolute+keyframes 且单飞，WindowController::seekTo 松手无条件调 m_player->seek(target)（删掉按 scrubLandedTarget 跳过精确段的旧分支，避免停在关键帧）；SeekBar 非章节刻度按下即 scrubStarted + scrubMoved，不用等松手；efreshFrame 在 m_seekActive 时让路。新增 --seek-latency-probe 探针（真实 WindowController 打开 --video、真实渲染管线，测 playing / click / paused 三组首帧与精确帧耗时，出口判据首帧 ≤250ms）与静态门禁 	ools/ci/check_seek_pipeline.py S1–S7 并登记进 ci.yml / elease.yml。读数（MS-7B54，4K HEVC 24fps 60s）：改造前 exact 首帧 802–1888ms；改造后 2s GOP+AAC 点击首帧 64.2/63.8/64.4/65.2/72.3ms、精确 457.9/455.5/363.1/258.0/453.9ms，playing 首帧 65–96ms、精确 246–445ms，paused 首帧 67–130ms、精确 319–520ms；10s GOP 点击首帧 72.6–104ms、精确 941–2044ms；探针 erdict=PASS，点击路径 min/max position 全程等于目标无回跳；门禁把拖动预览改回 exact 报红 2 条 exit 1、还原哈希一致 exit 0。配置不变，无迁移。
- **4.9.0-beta33（2027-01-01）：播放队列开合时标题栏/控制栏让位与恢复改为同一个进度驱动，过渡全程不再重叠**（T-123；代码 + 单测 + 静态门禁 + 机侧钉拍）：根因是 `dockInsetRight`、A/C 的让位宽度只看 `overlayName === "queue"`，收起时 `overlayName` 先清空、让位立刻归零，而面板还在 160ms 淡出，于是控制条先伸回全宽压在面板上；打开时 chrome 也先瞬移再淡入。改法：以 `queueLoader.reveal` 为唯一时基，每帧写入 `UiStateStore.dockReveal`（0..1），A/C 的 `dockReserve`/`columnReserve`、视频内缩、让位带、A 空态三键与 C 胶囊统一乘这个进度；`Dock.chromeReserve`/`queueSlideOffset` 与 `Metrics.videoInsetRight` 共用 `queueFullReserve`，面板整张贴着让位带边界从右缘滑入/滑出，替代旧 14px 平移淡入；`setVideoInsets` 去掉每帧 `applyWindowRegion`。门禁 `check_queue_dock.py` 增 Q10，单测 `tst_docklayout::queueYieldAnimatesWithPanelWithoutOverlap`、`tst_settings::uiStateDockRevealClamps`，钉拍 `PALUNE_SHOT_PIN=dock-mid` 固定 0.5 过渡帧。读数：A/C 终态 `dockReveal=1`、0.5 钉拍目检控制条止于面板左侧且无重叠；ctest 33/33、30 项静态门禁与 `check_exe_deps` 33 个 exe 过；Q10 注入旧写法 exit 1 还原哈希一致、单测注入离散让位 exit 1 还原 exit 0。配置不变，无迁移。
- **4.9.0-beta32（2027-01-01）：设置窗口改为按页懒加载，10 个设置页拆为独立 QML 文件，设置窗预热与首次打开不再编译整份单文件**（T-122；代码 + 构建期索引 + 门禁 + 机侧取证）：`qml/SettingsPanel.qml` 从 5,773 行降到 1,786 行，只保留页签/搜索/壳层；10 页拆到 `qml/settings/SettingsPage{General,Associations,Playback,Mouse,Subtitle,Audio,Shortcuts,Library,Storage,About}.qml`，每页一个按当前页 `active` 的 Loader，首屏只实例化当前页。搜索索引改为 `tools/gen/gen_settings_index.py` 构建期扫描 `SettingRow` 生成 `SettingsSearchIndex.inc`（108 条），由 `SettingsWindow::settingsSearchIndex()` 提供，搜到后按 `pageKey|label` 懒查目标行并滚动高亮。拆页同时修掉两处真实缺陷：页面宿主属性与面板根 id 同名导致注入为 null（快捷键页空列表/筛选失效），改为 `hostPanel` 注入；`SettingsWindow::setPage` 旧 `qBound(...,8)` 在新增鼠标页后把「关于」钳回存储页，改为读取 QML `pageKeys` 动态求上限。读数：`settingsPrewarmed` 3402→2837–2881ms（三轮）、`settings` 首开 8–10ms、`interactive` 2112–2156ms；`qml-check` 59/59、`ctest` 33/33、30 项静态门禁全过；10 页标准窗 + 通用/关于窄窗截图、搜索态截图与命令面板定位（`storage|缩略图缓存上限 → 已定位（索引 108 条）`，页 8 / 滚动 114）取证通过。门禁适配：音频页/存储页/设置页环境白名单改扫 `qml/settings/`，结构目录补 10 个文件与 70 文件总数，英文 TS 按新页面上下文迁移并重编 `.qm`/`.stamp`。配置不变，无迁移。
- **4.9.0-beta28（2026-12-31）：A 主题浮起播放队列左侧两角不再是直角，四角与窗口圆角一致**（T-119，代码 + 门禁 + 机侧读数）：用户截图复报「播放列表左侧圆角尺寸不对、露直角」。根因不是圆角令牌，而是 `QueuePanel.qml` 把 4.3.5 给「贴窗通高列」写的左半弧裁切（`clip: true` + `dockRing.x: -radius` + 宽度补 `radius`）一刀切到 `float` 浮起卡片：A 出厂是四周留 8px 缝的独立卡片，左缘并不贴窗，却被同样裁掉左半弧，只剩右两角圆。改法按 `cardMode` 分叉：`float` 时 `dockRing.x = 0`、`width = dock.width`，四角完整画出 `win.windowRadius`；`squeeze` 通高列保留左移与裁切，左缘仍与画面无缝。门禁 `check_queue_dock.py` Q7 从「两档都裁」改成按 `queuePanel.cardMode` 分档检查；红验证把 `x` 改回恒 `-radius` 报红 1 条 exit 1，还原 exit 0。机侧读数（A 主题浮起队列，1600×900 逻辑、2 倍屏，3200×1800 客户区）：面板盒 `L=2426 R=3181 T=18 B=1781`（756×1764 设备像素），左上/右上/左下/右下四角逐行内缩均为 14 → 8 → 5 → 3 → 2 → 1 → 0（8 行，半径一致），左右对称；`check_docs` / `check_version` / `check_i18n` 与 28 项静态门禁通过，`ctest` 32/32；`Palune.exe --version` 输出 `Palune 4.9.0-beta28`。配置不变，无迁移。媒体库面板鼠标逻辑（T-118）另起一项，未合入本版。
- **4.9.0-beta27（2026-12-31）：进度条缩略图终于能被真实悬停唤出，控制条空白区不再穿透任何鼠标操作**（T-117，代码 + 门禁 + 真实鼠标实机）：根因是底部悬停热区 `controlZone` 用 `z: 2` 压在布局槽 `layoutSlot`（`z: 1`）之上，它的 `HoverHandler` 即使 `blocking: false`、不拦点击，也会独占整条底带的悬停投递，下层 `SeekBar` 的 `trackMouse`（`hoverEnabled`）收不到 `onEntered / onPositionChanged / onExited`——纯悬停不出缩略图，只有按下松手还能落进 MouseArea，靠旧 `onReleased` 代写 `hoverRatio` 才「点一下出图」，移走也收不到 `onExited` 而不消失。修法：`controlZone` 降到 `z: 0`，隐藏时由它唤出、可见时由底条自己的 `HoverHandler` 上报 `uiState.barHovered`；`SeekBar.trackMouse.onReleased` 删掉 `hoverRatio` 代写，悬停比例只由 enter/move/exit 维护。按我追加的要求「在控制条上只有控制条内部的控件起作用，在空白区域不要响应鼠标的任何操作」，A 底条、C 胶囊、迷你底条各加一层覆盖整条的 `chromeBlankClickGuard`（声明顺序在 `ChromeSheen` 之后、控件布局之前，`acceptedButtons: Qt.AllButtons`、`onClicked`/`onDoubleClicked` 空处理、`onWheel` 里 `wheel.accepted = true`、不启 `hoverEnabled`）。门禁：`check_chrome_hover.py` 增 D6（`controlZone` 显式低于 `layoutSlot`）与 D7（`onReleased` 不得写 `hoverRatio`）；新增 `check_chrome_click_guard.py` 查三条控制条均有覆盖整条、吃全部按键、拦滚轮且不抢悬停的空白层。读数（2360×1328、2 倍屏，真实 P/Invoke 鼠标事件，A 布局）：光标落轨道生成 `27_w720.jpg`（27 秒、宽 720）并出 720×405 缩略图与 `00:27` 药丸；停轨道 4.6s 后主画面 00:20 条与图都在；移到条内空白缩略图立即消失；空白左键单击/双击后仍在播且窗口矩形 `738,330,3098,1658` 不变；右键无菜单、滚轮不改音量与进度、中键和两个侧键无动作；条内播放键能暂停、再点恢复；移出底带 3.4s 条隐藏。会红验证：C 条 `Qt.AllButtons` 退回 `Qt.LeftButton`、A 条删掉 `onWheel` 各报红 1 条 exit 1，还原后 exit 0。静态门禁 28 项直接绿（另有 `check_exe_deps` / `check_pixels` 需实参单跑），`check_version` exit 0，`ctest` 32/32（含 `qml_check`、`tst_playback_polish`）。配置不变，无迁移。
- **4.9.0-beta26（2026-12-31）：进度条缩略图按「仅悬停 + 四档」复核通过，并修掉进轨道那一刻的悬停比例赋值缺陷**（T-116，代码 + 门禁 + 机侧钉拍）：我把缩略图四项要求逐条对了代码与 beta24/beta25 机侧截图——只在指针停在轨道上且未按下时出图（拖动 / 点击只剩时间气泡，`pane` 证据 `drag-A-large.png`）；取的是光标位置而不是当前播放位置（主帧 00:09、缩略图与时间条均为 00:37）；四档显示宽 240 / 360 / 480 / 640、截帧宽 480 / 720 / 960 / 1280（机侧四档卡片量得约 480 / 720 / 960 / 1280 物理像素 @2x，缓存 `37_w480/720/960/1280.jpg` 实测 480×270 / 720×405 / 960×540 / 1280×720）；设置 → 通用有「进度条缩略图」开关、四段「缩略图尺寸：小 / 中 / 大 / 特大」槽且默认中档。复核时另查出 `qml/components/SeekBar.qml` 的 `MouseArea.onEntered: function (mouse) { seek.hoverRatio = ratioAt(mouse.x) }`：Qt 6.9 的 `MouseArea::entered()` 是无参信号（头文件 `void entered();`），进入轨道那一下 `mouse` 为 undefined、抛 TypeError 并跳过 `hoverRatio` 赋值，只是指针继续移动时 `onPositionChanged` 又把它补上，所以平时看着能用。改为 `seek.hoverRatio = ratioAt(trackMouse.mouseX)`，并新增 `tools/ci/check_mousearea_entered.py`：扫 `qml/` 每个 `MouseArea` 块，`onEntered` / `onExited` 声明形参即红（`DropArea` 带 `drag` 参数的合法写法不在范围内）。会红验证：还原旧写法 → `qml/components/SeekBar.qml:409` 红 1 条 exit 1；改回 → 85 个 MouseArea 块全绿 exit 0。静态门禁 29 项（27 项直接绿，`check_exe_deps` / `check_pixels` 需实参按原方式运行），`check_version` / `check_docs` / `check_i18n` 通过；单测 `tst_playback_polish` 24 passed（四档 480/720/960/1280 原有断言不变）。配置不变，无迁移。

- **4.9.0-beta25（2026-12-31）：全新配置首次打开设置不再顶着一条橙色告警，默认布局静默写回配置**（T-115，代码 + 单测 + 机侧截图）：我自己用干净配置跑 beta24 时看见的——设置 → 通用页的布局卡下面挂着一行橙字「缺少 [ui] theme，已回退到布局 A」。查下来是 `ThemeRegistry::resolveInitialTheme()` 把「配置里还没有这个键」跟「配置损坏」当成同一类兜底分支：`raw.isEmpty()` 就写 fallbackReason 并打 warn。可全新安装的 `settings.toml` 本来就没有 `[ui] theme`，只有改过布局的用户那里才有这个键，所以每个新用户第一次打开设置都能看到它，还带着界面上根本不该出现的内部枚举字母「A」。改法：空值走与旧 `theme=B` 相同的静默路径——落到经典布局、不设 fallbackReason、把 `theme = "A"` 写回配置，下次启动键就在了；另外两条真兜底（非法值、资源缺失）的文案从「布局 A」改成「经典布局」，与设置页的布局名称一致。读数：`tst_theme` 改 `missingKeyDefaultsToAAndWritesBack`（空配置 → 当前布局 A、fallbackReason 为空、重新读盘 rawTheme=="A"），保留 `invalidValueFallsBackToA` / `missingResourceFallsBackToA`；干净配置启动后设置 → 通用截图无告警行，`settings.toml` 出现 `[ui] theme = "A"`；单测 `tst_theme` 全绿、静态门禁 26 项、`check_version`、`check_docs`、`check_i18n` 通过。配置向后兼容，无迁移。

- **4.9.0-beta24（2026-12-31）：缩略图只在鼠标停在进度条上时出，拖动期不再叠图；尺寸改小 / 中 / 大 / 特大四档，原中档降为小档**（T-114，代码 + 单测 + 机侧截图）：我说的是「缩略图是在调节进度的时候用的，在当前位置上显示缩略的意义在哪，我直接看视频画面不就行了吗？鼠标在进度条上时才显示光标位置的缩略图；现在大号的缩略图还是太小了，改成小、中、大、特大四档，把目前中档的大小作为小档」。查下来两处都在我这边：`thumbWantedBucket` 把拖动也算进显示条件，可拖动期画面已经跟着指针走（T-111），同一位置再盖一张缩略图既重复又挡画面——现在只有「指针停在轨道上、dragRatio<0、悬停生效」才要缩略图，按下进入拖动就清掉图和桶、退回纯时间气泡，松手若指针还在轨道上再按悬停位置出图。尺寸四档：小 240 / 中 360 / 大 480 / 特大 640（显示宽，截帧宽为 2 倍 480 / 720 / 960 / 1280），默认仍是中档；`ui.seekThumbSize` 认 `xlarge`，旧配置三档值原样有效，非法值仍回中档；设置页四段槽与两行说明同步，英文补 `特大 / Extra large`。读数：`tst_playback_polish` 24 passed（档位宽改为 480/720/960/1280，真实样本：小档出图 480 宽、特大档出图 1280 宽、二次命中同址）；1280×720 机侧截图 `thumb-small.png` 卡宽 240、`thumb-medium.png` 360、`thumb-large.png` 480、`thumb-xlarge.png` 640；`PALUNE_SHOT_PIN=seek-drag,chrome-hover` 的 `thumb-drag.png` 只有 `00:37` 时间气泡、无缩略图；设置页截图四段「小 / 中 / 大 / 特大」选中「中」，行内不溢出；`qml_check` 通过、静态门禁 26 项全绿、`check_version` 与文档预算通过；i18n 1060 条 / 126,415 B。配置向后兼容，无迁移。

- **4.9.0-beta23（2026-12-31）：进度条悬停与拖动时显示该时刻的画面缩略图，设置里可开关并选小 / 中 / 大三档**（T-113，代码 + 单测 + 机侧截图）：我说的是「设置中增加进度条缩略图选项，并且可以设置缩略图的尺寸（小、中、大三档），因为有缩略图但太小看不清，需要相对精确定位时约等于没用」。现在鼠标停在进度条上或按住拖动，时间气泡的位置换成「该时刻画面 + 时间药丸」，关掉开关后只剩时间。截帧在独立的 `vo=null` 后台实例里做，不动正在播放的内核；按整秒桶存缓存（按文件路径分目录、上限 64 MiB、超了删最旧），缓存命中同步返回、未命中生成完再回；悬停 90 ms 防抖，桶对不上不换图。设置 → 通用 加两行：「进度条缩略图」（`ui.seekThumb`，默认开）与「缩略图尺寸」（`ui.seekThumbSize`，小 / 中 / 大，默认中；截帧宽 320 / 480 / 720，显示框宽 160 / 240 / 360）。读数：单测 `tst_playback_polish` 24 passed、真实样本 207 ms 出图；三档缓存 `37_w320.jpg` 6,313 B / `37_w480.jpg` 10,085 B / `37_w720.jpg` 20,165 B，关闭时不生成文件；1280×720 机侧截图量得缩略图卡 160×90、240×135、360×203，关闭只剩 `00:37` 气泡，设置页两行并排可见；补一处蒙版坑——MultiEffect 的 `maskSource` 必须开 `layer.enabled`，否则整张图不画。`ctest` 单跑 `tst_playback_polish`、`qml_check` 通过，静态门禁 26 项全绿；i18n 1059 条。配置向后兼容，无迁移。

- **4.9.0-beta22（2026-12-31）：拖进度条时画面跟着指针走，松手不再卡一下；调节进度的 OSD 按方向分前进 / 后退两个图标**（T-111 / T-112，代码 + 单测 + 机侧日志）：我说的是「调节进度条不跟手，画面要卡一下才到调节的时间」和「OSD 往前、往后应该用不一样的图标」。查下来拖动期只有预览百分比在动，播放器要等松手才收到那一次精确 seek——中间那 0.1～0.6 秒画面还停在旧位置，读起来就是卡一下。现在拖动一开始先把内核暂停（不翻界面上的暂停键），指针每到一个新位置就按「单飞」发一次精确 seek（`absolute+exact`，上一个 `PLAYBACK_RESTART` 落地后才发下一个），落定即显示该帧；松手时若预览已落在目标 ±0.05 秒内就不再重解，只放开暂停；章节跳转、取消、换文件都会先收尾预览。拖动期间不抓缩略图（`tryCaptureThumbnail` 见到 scrub 或 1.2 秒内有过 seek 就跳过），免得同步 `screenshot-to-file` 占住 GUI 线程 0.3 秒。OSD 方向由 `WindowController::seekOsdIcon(从, 到)` 按起止时间判：往回超过 0.2 秒画 `seek-back.svg`，其余画 `seek-forward.svg`。读数（`sample60.mp4` 1280×720，`--ui-actions` 每步 1.4 秒，`PALUNE_MPV_VERBOSE=1`）：`pause=true` 之后 `execute seek (to 30.000 flags 32)` → 31 ms 后 `first video frame after restart shown`，45 秒 156 ms、10 秒 30 ms；拖到 45 秒**不松手**时抓到的截屏已是 `00:45` 那一帧（`t111\s2.png`）；松手 `seekTo:10` 日志只有 `seek OSD：seek-back.svg @ 00:10` 与 `pause=false`，没有第二次 seek。单测新增 `seekOsdIconFollowsDirection`（含 ±0.2 秒死区、跳片头两例），`ctest` 32/32 全过，静态门禁 26 项全绿；`specs/capabilities.tsv` 增 `seekScrubBegin` / `seekScrubTo` / `seekScrubEnd` 三条 internal。配置不变，无迁移。

- **4.9.0-beta21（2026-12-31）：B 主题整套删掉，只留经典与沉浸两套布局**（T-110，代码 + 门禁 + 单测）：我说的是「B 主题不要了」。它不是换皮，而是一整条维护线：布局本体 46 KB、主题枚举、设置页第三张卡、七枚只有 B 读的令牌、九条门禁里的 B 判据（含整支 `check_b_bottom_bar.py`）、单测 B 用例、走查表二十个 B 场景、五十八条英文文案。旧配置按「`theme=B` 静默落到 A 并写回」处理——那个值当初是我定的合法值，不该让用户看到一条红字来解释我的决定。主题键位收成 `1` 经典、`2` 沉浸。

- **4.9.0-beta20（2026-12-31）：控制条回到「浮卡」，四周各有 8 的缝，与窗缘和播放列表之间都不再贴死**（T-109，代码 + 机侧读数）：我说的是「A 主题的控制条和窗口边缘的间距没了，控制条和播放列表的间距也没了」。查下来是 beta13（T-99）那一改的副作用：为了让「窗口底部那条黑线」消失，我把 A 与 B 的控制条三边贴死窗缘、右端只让列宽、连四周描边也删了，于是控制条变成了「窗口的一条边」。这一版把它改回「浮在画面上的卡」——左/下留 `spaceM` 8，右端 = 左缝同值（不让位 8、让位 `让位带宽 + 8`，走 `LayoutMetrics.chromeRightGap`），圆角仍取窗口圆角本身，四周补回 1px 描边，上缘那条 hairline 退场（描边已经表达边界，两条会叠成双线），`chromeFlushRight` 与 `barRightFlush` 一并删掉，不再有第二个表述。**两次反复的判据其实是「缝的分布」，不是「有没有缝」**：只在底边留一道缝，它横贯整窗、两端接到窗角，加上浅色底板截在它上面，读作「窗口底部一条黑线」；四周一致留缝时，它是卡片四周的一圈底，读作「卡片浮在画面上」。缝里露出什么也变了——T-74 单窗管线之后画面由 `VideoHost` 在场景图里画、铺满整窗，缝里是画面本身，不再是 beta13 时代的窗口清屏色。读数（1440×900 抓图，1 倍，读数即逻辑像素；量法：逐行统计亮度 >100 的占比定出控制条上下缘，再在近底部一行扫左右）：A 修前左 0 / 底 0 / 右 0 → 修后 **左 9 / 底 9 / 右 10**；B 修前 0 / 0 / 0 → 修后 **左 9 / 底 9 / 右 10**（9 = 8 缝 + 1px 描边近似，右 10 含面板卡片投影 1px）；C 的浮起胶囊本就有 25 的落差，不动。门禁反向三组：`check_concentric.py` R3/R4 从「三边贴死」改成「四周必须留 `spaceM` 且右端走 `barRightReserve` / `列宽 + spaceM`」，R9 从「不许描边、必须有 hairline」改成「必须 1px 描边、不许再有 hairline」；`check_queue_dock.py` Q7 改成「顶栏与控制条都走 `barRightReserve`，出现 `barRightFlush` 即红」。会红验证：把 A 的 `bottomMargin` 改回 0 → R3 报「A 控制条的底边没有留 spaceM 缝：卡片会贴死窗缘」exit 1，还原 exit 0。单测 32 套、静态门禁 27 项、文档预算全过。配置向后兼容，无迁移。（T-108，代码 + 机侧读数）：我说的是「为什么把控制栏、面板的间距全给去掉了，现在界面看起来有点挤；而且播放列表的面板明显有问题，描边外面还有白色底」。查下来两件事是同一处——队列面板离窗缘的那条缝。缝里铺的是让位带底色，而那条底色跟着「有没有画面」走：有画面是 `stageVideo`（#0b0c10），没画面是 `stageIdle`（#eceef2）。空态 A 右缘逐像素是「面板白 255 → 描边 177 → 缝 236,238,242×8」，那条浅灰与面板白只差 18 级，读起来就是「描边外面还有一圈白底」。为什么之前没发现：这一路所有截图都带 `--open` 拍，缝里恒是黑的，空态这个格子从来没进过取证矩阵。改法是把缝收成**一个来源** `dockInset`（`rightMargin`/`dock.y`/`usableHeight` 三处都读它），并且由 `hasFile` 决定取值：没有画面可浮的时候不浮（缝 0，面板就是窗口的一部分，没有「外面」可露），有画面时给回 `spaceM` 8（T-79 为「有画面时也看见弧」把缝一路收到 4，卡片贴死窗缘，就是「间距被去掉」的由来；T-95 之后弧只取窗口圆角、不再与缝配对，收窄缝的理由已经不在）。`Dock.chromeReserve` 同步到 `spaceM`，`tst_docklayout` 的卡片 reserve 读数 364 → 368（1440 − 368 = 1440 − 360 − 8，画面右缘仍等于面板左缘，不开凹口）。读数（1440×900，2 倍屏，`--ui-capture`）：A 空态右缘修前「白 38 / 描边 2 / 浅灰 8」→ 修后「白 38 / 描边 2」，白底归零；A 有画面右缘修前缝 8 设备像素（4 逻辑）→ 修后 16（8 逻辑），顶/底同比；B、C 是通高列、缝 0，两态都不动。门禁 `check_queue_dock.py` 新增 Q9「`dockInset` 必须看 `hasFile`」，Q3/Q3b/Q8 改判 `dockInset` 单一来源；会红验证：把 `hasFile` 从 `dockInset` 里摘掉 → Q9 报「空态仍留缝，描边外会露出一圈浅灰白底」exit 1，还原 exit 0。单测 32 套、静态门禁 27 项、`check_version.py`、文档预算全过。配置向后兼容，无迁移。

- **4.9.0-beta18（2026-12-30）：控制栏与标题栏拆成两条带，各管各的亮与灭**（T-106，代码 + 机侧读数）：我说的是「控制栏、标题栏、播放列表根据各自的热区独立唤醒，控制栏、标题栏的热区优先级高于播放列表，右侧热区要排除顶部和底部的重叠部分」。上一版只落了后半（右缘热区让开上下两条带），前半一直没做——旧实现里 chrome 只有一个 `chromeVisible` 加一个 0..1 的 `chromeReveal`，底部 `controlZone` 与顶部 `topZone` 谁被悬停点亮都是同一个布尔，隐藏也由一只 `chromeHideTimer` 统一收（条件写成「两个热区都不在才跑」）。于是想去右上角关窗，鼠标扫过顶部，底部控制条跟着一起弹出来；从底部滑过，标题条也一起亮。两个地方，一个开关。改法是把状态拆成两条带：`UiStateStore` 新增 `chromeTop/BottomVisible` 与 `chromeTop/BottomReveal`，`chromeVisible`/`chromeReveal` 降级为派生（OR / max），由一处 `syncChromeAggregate()` 维护、**只在真翻面时发信号**（第一版没做这件，播放中每帧 reveal 动画都在发聚合变化，三套布局跟着每帧重算，校验看不见、真机上是卡）；整窗入口（`setChromeVisible(bool)`、快捷键 `toggleChrome`、全屏进出、最小化恢复、抓图强制常显）语义不变，一次写两条。热区侧：延迟亮相拆成两只 gate（共用一只会被对侧「离开」把刚排上的队 stop 掉，只在两条带交替快扫时显形），隐藏计时器拆成 `chromeHideTimerTop`/`chromeHideTimerBottom`，各自只排除自己那条热区、到点各自用 `cursorInTopBand`/`cursorInBottomBand` 兜底；窗口日志从两项读数扩成六项。三皮肤 11 处 reveal 逐条归位（A 空态三键与顶栏、B 顶栏与窗控三键、C 标题胶囊与窗控三键归顶带；A 底栏、B 控制条、C 底部胶囊归底带；C 全屏 2px 进度条归顶带），B 右侧通高检查器列不属任何一条带、保留读聚合并写注释（归 T-104 一并定）。读数：新增 `--chrome-band-probe`（真实 1180×700 窗口、钉输入、带 `--media` 真播放）四步 PASS——只钉底带得 `top=false/0`、`bottom=true/1`，只钉顶带反之，两条都不钉得两者皆 false，几何 `top=56`、`height=516`、`56+516=664-92`、`geometryOk: true`；无媒体时给 SKIP-NO-MEDIA，不拿几何冒充收敛结论。截图侧 `.state.json` 从聚合两项扩到四条带读数；六张图（A/B/C × 钉顶带/钉底带，1440×900，`PALUNE_MPV_VO=null` 让舞台纯色）逐张量两带墨迹占比：A 0.0/93.5 与 1.5/0.0、B 22.2/100.0 与 88.9/22.2、C 0.0/43.7 与 5.1/0.0，判 PASS（B 两侧各 22.2% 是通高列常驻，与 22% 列宽吻合）。判据 `uiStateChromeBandsAreIndependent`（初值两带皆亮、只灭顶带聚合仍亮、两带皆灭才灭、单带不影响另一条、进度逐带 + 聚合取 max、越界夹 0..1、整窗入口一次写两条）；门禁随语义改两处，`check_chrome_hover.py` D2 从「找一只 `chromeHideTimer`」改成分别校验两只并加「互不引用对方热区」（不改则判据空转通过），`check_library_sheet.py` D4 正则放宽到 `uiState.chrome(?:Top|Bottom)?Reveal`（只认旧名会把改完的皮肤判成没有可见逻辑）；会红验证：往 `chromeHideTimerTop` 注入 `!controlZone.hovered` → 红并提示「两条带又粘回去了」，还原绿。单测 32 套、静态门禁 27 项、`check_version.py`、文档预算全过。配置向后兼容，无迁移。

- **4.9.0-beta17（2026-12-30）：A 的播放列表改成「开关 + 抽屉」——按钮只当开关，列表跟着鼠标进出**（T-105，代码 + 机侧读数）：我说的是「控制栏的按钮只作为显示和隐藏的开关，按钮为显示时播放列表失去焦点自动隐藏，鼠标移动到右侧时自动显示；按钮为隐藏时不自动显示」。查下来旧代码只有一个 `queueDockOpen`，它同时干两件事——「按钮点亮没点亮」和「面板在不在屏幕上」。一个布尔被两个意图写，就成了「点一次开、点一次关」，面板被别的原因收起来时按钮还亮着，点亮但没面板时点一下变成「再开一次」。改法是把两种状态拆成两个位：开关位 `ui.queuePinned`（持久，按钮、面板图钉、右键菜单翻的都是它）、显示位 `queueDockOpen`（不持久，开关开着时由指针决定进出）。判定集中到 `qml/components/QueueDock.js` 的三个函数：`shouldShow()` 回答「这一拍该不该在」（开关关着直接否），`edgeBand()` 算右缘热区可用段（上让顶带、下让底带，窗口太矮返回 null 不设陷阱），`toggled()` 只翻开关位；三皮肤同一套语义，不做 A 独有分叉。两个时间常数不算令牌：400ms 保护窗（刚唤出时指针还在往面板里走）、700ms 收起延迟（立刻收会让「从右缘滑进面板」这段路走完就没东西）。实测另撞出一处必须补的：**点按钮打开后 700ms 面板会被自己的规则收掉**——点按钮那一刻指针在底部按钮上，既不在面板也不在右缘；补 2500ms 停留窗、指针一进面板就清零，「进过再离开」立刻回到跟指针走。顺带两处：Esc 与面板关闭键不再只收面板，而是连开关一起关（否则「按了 Esc 面板没了，鼠标蹭一下右缘它又出来」）；抓图通道改走新动作 `showQueue`，不再用已是切换语义的 `openQueue`（实测连拍两张，一张有面板一张没有）。判据 `tst_queuedock` 11 例，两条是核心——`hiddenPinnedIsAlwaysFalse` 穷举 16 面组必须全否、`explicitOpenHoldsUntilStickyExpires` 管停留窗内外与清零；把停留窗那行注入成 `if (false && …)` 红 1 条，还原 11/11 绿、`QueueDock.js` SHA256 与注入前一致（`A6500719…`）。机侧探针 `--queue-dock-probe` 九步写成 JSON 自判：关着时贴右缘不弹、点按钮开、停留窗内留、过期收、回右缘再弹、指针离开收、Esc 连开关关掉、关掉后贴右缘不弹，全部 PASS，右缘热区读数 `top=56`、`height=612`（窗口 700 高）。探针首跑曾 FAIL，根因把唤出动作写在 `HoverHandler.onHoveredChanged` 里——真实指针能唤出、钉住输入唤不出，两套行为量的不是同一个界面；改挂到 `queueEdgeHovered` 输入属性上才一致。单测 32 套、静态门禁 27 项、i18n 1116 条全过。配置向后兼容，无迁移。
- **4.9.0-beta16（2026-12-30）：进度条拖完那一下「卡」，是松手瞬间换了数据源**（T-103，代码 + 机侧读数）：我说「调进度条时不跟手，总会卡一下」。查下来不是渲染卡顿，是松手那一刻把拖动比例清零、改回播放器的 `position`；而 mpv 的 `position` 要等 `absolute+exact` seek 解码到目标帧才变。于是滑块先弹回**旧**位置，等 seek 完成再跳到新位置——一次拖动读起来就是「拖完卡一下」。位置并没有算错，错的是「松手瞬间该用谁的数」。改法：松手后进入**待落定**——滑块停在落点，等 `position` 追上来（容差 0.35s）或超时（4s）再交还实时值；判据抽成 `qml/components/SeekScrub.js`，填充、滑块、时间标签三处同源，章节跳转也走同一条路。机侧读数（离屏 480×96、时长 1200s、从 300s 拖到 840s）：修前拖动中填充 0.700 而标签仍停在「05:00」，**松手瞬间填充回 0.250、标签「05:00」**，180ms 后仍是 0.250，直到播放器到位才跳到 0.700 /「14:00」；修后松手瞬间就是 0.700 /「14:00」，到位前后无跳变。顺带修掉一处边界：mpv 刚起或刚换片时 `position` 可能是 -1，标签会画到轨道外，现在先夹进 `[0, duration]`。新增 `tst_seekscrub`（10 例，含「松手后必须显示落点」核心回归），把落点分支注入回旧行为红 2 条、还原 11/11 绿；另加机侧探针 `--seek-scrub-probe`，把六步读数连同标签原文写成 JSON，修前 FAIL / 修后 PASS。单测 31 套、静态门禁 27 项全过。配置向后兼容，无迁移。
- **4.9.0-beta15（2026-12-30）：A 的队列面板上下缝对齐成同一条（4），「底部间距明显不一样」消失**（T-101，代码 + 机侧取证）：你说的「A 的右侧面板底部间距明显不一样」量下来是上缝 4、下缝 12（2 倍屏 8 / 24 设备像素），差 8 逻辑。根因不是新写的值，而是 T-79 把卡片缝从 `spaceM` 收到 `spaceXS` 时**只改了定位、没改扣减**：`dock.y` 已读 `spaceXS`，`usableHeight` 还按 `spaceM * 2` 扣，于是上边离窗 4、下边离窗 12。改法一句——扣减改 `tokens.spaceXS * 2`，让「缝」只有一个来源：谁决定离窗缘多远，谁就同时决定上下各扣多少。判据新增 Q8：同时抓 `dock.y` 与 `usableHeight` 用的令牌，不同源即红、缺任一也红；注入 `spaceM * 2` 得「Q8 卡片档上缝（spaceXS）与下缝扣减（spaceM）不同源」exit 1，还原 exit 0。机侧读数（走查 D2 队列长列表、2880×1800、2 倍屏，面板列取五点、以窗顶前三行作舞台底基准，按列自证而非与画面列对比——修后截图底部 chrome 是显示态，左列底部已成浅色底板 228,229,231，拿它当基准会把整段窗底判成面板）：A 上缝 5 → 5、下缝 13 → **5**，差 8 → **0**（5 = 4 缝 + 1 描边）；同一处改动在 B/C 悬浮档同样生效，D4/D6 均为 5 / 5。单测 30 套、静态门禁 27 项、文档预算全过。配置向后兼容，无迁移。

- **4.9.0-beta14（2026-12-30）：窗顶到 chrome 内容只留一条线（8），三套皮肤的按钮不再上下跳**（T-100，代码 + 机侧取证）：用户说的是「顶部 LOGO 和按钮到窗口顶部很别扭，A 的间距太大，B 的间距太小」。量下来不是两个值，是四个：A 有画面时内容在 84 高的顶栏里居中 = 34，A 空态那枚独立三键 = 16，B 在 36 高的顶栏里居中 = 2，C 取 `spaceXL` = 16。同一块屏幕上，开个片子按钮就跳 18px，换个皮肤再跳 30px——这是「同一件事有四个表述」的老毛病，只是这次表述藏在各皮肤自己的居中算式里。改法：新增令牌 `chromeTopInset`（= 8，与 `spaceM` 同档），窗顶到品牌字/标题/窗控三键的距离一律取它；A 的空态三键与有画面三键都归到这一档，A 顶栏贴死窗顶（原留 `spaceM` 8，那条缝加进内距就是 34 的来源）；B 的三键不再按「顶栏居中」算，直接读令牌，同时顶栏高度 36 → 48（8 + 32 按钮 + 8），否则 8 的顶距塞不进 36；C 的三键由 `spaceXL` 收到 8，浮动身份仍由底部胶囊承担。文字与按钮不是顶对齐而是共用一条中心线（`chromeTopInset + ctrlH/2`），字号不同的品牌字与标题才不会一高一低。判据新增 R10：`Tokens` 必须有 `chromeTopInset`，A 两处、B 两处、C 一处的顶边必须走它，且不许再出现「用条高减按钮高除以二」的居中算式；两条注入（C 改回 `spaceXL`、B 改回居中算）分别会红，还原 27/27 绿。机侧读数（走查 T1/T3/T5，2880×1800、2 倍屏，按列自窗顶向下找第一条非舞台色像素）：A 34 → 8、B 2 → 8、C 16 → 8（设备像素 68/4/32 → 16/16/16）。配置向后兼容，无迁移。

- **4.9.0-beta13（2026-12-30）：贴窗通条不再与窗缘留缝，窗口底部那条黑线归零**（T-99，代码 + 机侧取证）：我盯的是「所有主题底部都有一条黑线」。查下来它不是描边，是缝——A 与 B 的控制条一直带着「离窗缘 spaceM / barGap」的缝，缝里露出来的是窗口清屏色（近黑 11,12,16），深色档下就是窗底一条黑带。这条缝在 4.2.0 的身份是「给条留呼吸」，4.3.5 又被写成「右缝 = 左缝」，两次都在描述它有多宽，没人问过它该不该存在。现在的口径：贴窗通条是**窗口的一条边**，不是浮在画面上的卡片——A 的控制条、B 的控制条四边贴死窗缘（左/下贴 0，右端只让列宽，不再叠加呼吸缝），靠 `radius: win.windowRadius` 与窗角重合收边；C 的浮起胶囊不动，它那 25 逻辑的底部落差是形态本身，不是缝。缝归零后不能再留四周描边——左/下/右三条边正好压在窗缘上，读出来就是「给窗口描一圈轮廓」，这条写法 4.4.0 已经否过；分界改由条内侧上缘一条 1px 线表达，两端各让开 `radius`，免得与圆角相交溢出。算式只留一处：`LayoutMetrics` 新增 `chromeFlushRight(reserve, squeezing)`，A 新增 `barRightFlush`，B 的 `barGap` 直接删掉定义——它已经没有任何读者，留着只等下一次再从它算出一道理。判据反向：`check_concentric.py` 的 R3 原写「A 控制条的底缝必须是 spaceM」（正是要推翻的那条），改成「三边贴死 + 右端走 barRightFlush」，另加 R9「贴窗通条不许四周描边、必须有内部分界线」；`check_queue_dock.py` 的 Q7 由「顶栏与控制条共用 barRightReserve」改成「顶栏走 reserve、控制条走 flush」。机侧读数（走查 T1/T3/T5 钉住 chrome，2880×1800、2 倍屏，按列自底向上数近黑段）：A 修前 18 设备像素（9 逻辑 = spaceM 8 + 1 边框）→ 修后 **0**；B 修前 26 设备像素（13 逻辑 = barGap 12 + 1）→ 修后 **0**；C 50（25 逻辑）→ 50 不变，属浮起落差。三皮肤左右暗带均为 0。单测 30 套、静态门禁 27 项全过。配置向后兼容，无迁移。

- **4.9.0-beta11（2026-12-30）：媒体库覆盖面板贴窗的两个右角改画窗口圆角本身**（T-96，代码 + 机侧取证）：媒体库上/右/下三边贴死窗缘、`radius` 一直是 0，角全靠 DWM 裁。面板自己不画角就等于把角的大小交给窗外合成器——最大化、清 Region 或任何 DWM 不裁的场合，它就是四角笔直的板子。改法是只给**贴窗的右上/右下两角**取 `win.windowRadius`（A/C = 8，B = 4），左缘两个角保持直角（左缘是压在画面上的直缝，切了就是缺口）。半径等于窗口圆角时面板弧与窗口弧重合，不鼓出窗角，也不再依赖 DWM。查证时另发现 B 皮肤写着「圆角、四边各留一道窗缘、描边」，而那条算缝隙的属性早被删、只剩一句悬空注释，B 与 A 的几何完全一样——注释按实况改写，「浮起身份」挂 T-96。新增静态闸 R8（右角必须 `win.windowRadius`、整块不许写 `radius:`、左角不许给半径），四条注入（删右角 / 整块写 `radiusS` / 左角给半径 / 右角改回同心减法）全部会红，还原 27/27 绿。机侧读数（2880×1800，2 倍屏，按行量右上角水平内缩）：A 修前 30 行全 0（直角），修后 15、10、9、7、6…→0，弧跨 15 行约 8 逻辑像素；B 修后 7、4、3、2、1…→0，约 4 逻辑像素（= B 的窗口圆角）；左缘那一列三皮肤 20/20 行都是面板色，左角仍直角无缺口。单测 30 套、静态门禁 27 项全过。**同版另修版本号判据**：alpha / beta 编号上限原写死 10，第 11 个迭代日一到，CI 第一步与运行时自身的 `Version::parse` 同时把 `4.9.0-beta11` 判非法——包里的程序连自己的版本号都解析不出来（更新器读当前版本即失败）。beta 号是迭代计数、不是质量承诺，上限抬到 99（`major.minor.patch` 的 minor / patch ≤ 10 与 RC 不设上限不变），README / CMake / `check_version.py` / `validateVersionRule` 同步，单测补 `beta11` 可解析、三位数序号仍拒。配置向后兼容，无迁移。- **4.9.0-beta10 已于 2026-12-30 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：截图那一格的「管线打穿」是误判——真因是片子还没加载完就按了截图（2026-12-30，代码 + 机侧取证）：上一轮我把「T-74 单窗管线之后截图必失败」写成了架构常数，这次先做最小验证矩阵再动刀——三条矩阵共 26 跑，`screenshot-to-file … subtitles` 在 `vo=libmpv` 下 **25 次出图**（新包 13/13；beta9 老包 13 跑出 12 张，含 `seekTo:12,screenshot`、含带 subrip 字幕轨的样本）。两次真失败都留了原话：一处是 `mpv: Cannot open file … No such file or directory`——走查脚本用 `-RepoRoot .` 把样本路径变成相对路径，应用按自身目录解析，片子根本没打开；另一处 `FILE_LOADED` 比截图晚 13 秒（软光栅下加载慢），截图撞在「还没有当前帧」上。原文那 8/8 失败全部落在默认 2600ms 那一档。修三处：①单张截图改等帧——`fileOpen && position() > 0` 才截，150ms 一拍、上限 15s、不阻塞 GUI；②失败原因不再一律说「请检查保存目录」，改分「播放器还没准备好 / 截图目录无法创建：<路径> / 取不到当前画面帧（mpv 原话）」；③走查脚本 `$RepoRoot` 绝对化，`--open` 前置守卫拒绝相对路径与不存在的文件（相对路径场景直接抛，不再让产品背假红）。机侧修后 6 例：4 张真图 495,981 / 211,646 / 216,908 / 192,687 B（文件名含片内时间码，seek 后截的是 12s/13s 位置），故意指向不存在文件那例 15 秒后如实报错、日志只 1 行。`INTERACTION.md` 补 G 节定口径：入图的是视频画面 + 当前字幕，OSD、控制条、面板不入图。配置向后兼容，无迁移。- **阻塞基线：稳态播放与界面走查都不再出现 >120ms 的 mpv 锁等待，但截图这一格当时判错了**（2026-12-30，仅文档 + 一个台架脚本）：T-70 一直只有「日志里偶尔有 329～1953ms」这种印象，没有读数，所以我先补台架再谈改线程模型。新台架 `tools/qa/measure_gui_block.ps1` 把 `MpvClient::poll()` 那条看门狗的日志行当读数收：每条带「相对启动的偏移」，并顺手把 `启动时间轴`（qtReady → firstFrame → interactive）一并记下，否则分不清阻塞发生在首帧前还是播放中。台架开跑前先自证机器静（T-71 的前置先在这里落地）：CPU 取 5 拍均值、闸 35%，有编译进程直接拒跑，不达标等 5 秒重采两次再说。阈值为什么是 35%：本机常驻 dockio / 豆包 / ToDesk，静置均值就有 15～25%，闸压到 25% 会永远拒跑；磁盘 `PercentDiskTime` 实测到 188～343%（多请求栈下本来就会超过 100%，其中一半还是台架自己写日志写出来的），所以只打印不设闸。beta9 打包树读数：纯播放 3 轮 × 30s，阻塞事件 **0 条**，`firstFrame` 2596 / 2630 / 2739ms；走查 D24、I3 各一次同样 0 条 >120ms。但这不等于 T-70 可以收口——与 T-68 记的 605 / 755ms 对不上，差异点是 I3 的截图这次直接失败了，没有走到「空帧重抓」那条重路径，所以只证明「稳态播放 + 一次走完的走查不产生阻塞」。**顺带查出一条硬缺陷**：截图（单张、连拍、pq 探针三处共用 `MpvClient::screenshotToDir`）在 T-74 单窗管线（`vo=libmpv`）之后再没成功过，beta9 上连跑 8 次 8/8 失败，日志固定两行 `截图失败：error running command` + `mpv: Taking screenshot failed.`，界面提示「截图失败，请检查保存目录」。T-34 当年判「连拍已完成」依据的是 4.6.1 证据，从 12-28 换管线起就失效，beta1～beta9 九个包没人重验这一格。现在立 T-94，`PRODUCT.md` 那一行从「部分（缺 GIF）」改判「要做」。配置向后兼容，无迁移。
- **功能对账：补登五条「文档说要、代码没有」的欠账**（2026-12-30，仅文档）：把 4.9.0-beta9 的功能面按代码对了一遍——103 条动作（74 用户动作 + 29 内部探针）、10 页设置约 106 行、111 个偏好属性、30 套单测。查出五条落在账外的能力：随机播放、外挂音轨、按帧号跳转、任务栏跳转列表、进度条悬停缩略图预览。前四条的共同点是 `docs/PRODUCT.md` 写着「并入某批」，那一批也标了完成，但功能从未开工，挂账表里同样没有这一行；第五条更糟——`PRODUCT.md` 直接判成「有（`ThumbnailProvider`）已对齐」，而那个 provider 只被媒体库当封面缓存用，进度条悬停至今只有时间气泡。现在五条各自成项（T-89～T-93），每条带出口判据与漏账原因，`TODO.md` 挂账 9 → 14。同一轮把 `PRODUCT.md` §3 的判定列按代码回填：它停在 12-26 首版，B2～B4 做完的十余项（命令面板、队列拖拽与 m3u8 存载、变速 0.1 步进、连拍、A-B 导出、PiP、库内检索、`--start/--end`）一直写着「要做」，照它排期等于把做完的事再排一遍。判定口径补第五档 `部分`（能力有、但入口或形态还不到参照物那一档），四张表共 45 行，已更好 11 / 已对齐 21 / 部分 2 / 要做 6 / 不做 5。`check_docs` 的 `TODO.md` 预算随条目从 54 KB 抬到 57 KB（实测 56.4 KB）。配置向后兼容，无迁移。
- **4.9.0-beta1～beta9 补齐中英双语发版说明**（2026-12-30，仅文档）：这九版此前只有打包记录没有发版说明，英文界面因取不到 `docs/release-notes/<版本>.en.md`，更新提示退回「只显示版本号」（3.8.0 建立的通道空转了整整一个系列）。现在九版中英各一份、结构一致，英文对齐 `4.8.1.en.md` 的写法与收尾句。顺带改掉 `4.9.0-beta8` §五那条已被复测推翻的判据：原文写「颜色数 ≥120 判抗锯齿 / ≤80 判硬边」，实测同机同窗的颜色数在 25～227 之间随窗面内容摆动，阈值只会误判，改成机制因果判、像素读数只作旁证。为防止再空转，`check_docs.py` 加了 D5：3.8.0 及以后的每份发版说明必须有对应的英文版，缺一份就红（历史版 3.7.0 以前不受约束）。配置向后兼容，无迁移。
- **4.9.0-beta9 已于 2026-12-29 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：圆角复测时撞上的更硬的一条——没有硬件 OpenGL 的机器（远程桌面、虚拟显示适配器、老显卡）装完打不开，只弹 Qt 的 `Failed to initialize graphics backend for OpenGL`。根因是打包链漏了软件光栅器：`windeployqt` 只在这个 exe 直接导入 `opengl32.dll` 时才部署 `opengl32sw.dll`，Palune 走 Qt 自己的 GL 入口于是被跳过；本机 Qt 6.9.3 的 `bin` 里也没有这个文件，而 CI 的 aqt Qt 有——「CI 绿」一直掩盖着本地包的这个缺。现在由 CMake 安装阶段显式落位（取文件顺序「所用 Qt 的 `bin` → `third_party/opengl-sw`」，两处都没有直接失败），打包白名单与 `build-record.json` 的 `runtimeDeps` 同时记它，来源与校验值进 `third_party/MANIFEST.md`。判据新增 `tools/qa/probe_software_gl.ps1`（两轮启动：强制 `QT_OPENGL=software` 与不设变量自动兜底，都必须由应用自己写出窗口帧、日志不得出现 GL 初始化失败原话；颜色众数只作旁证）。本机读数：两轮窗口帧 1,411,150 B / 268 色与 1,731,106 B / 355 色判 PASS；同一安装树硬链复制、只去掉该 DLL 的红轮读回 `Failed to load opengl32sw` / `Failed to create RHI` 且无窗口帧，判 FAIL。另修 `windeployqt` 偶发返回 1 时只剩一个退出码的问题（把它的输出带进报错）。代价：安装包 +20,639,888 B。配置向后兼容，无迁移。
- **4.9.0-beta8 已于 2026-12-29 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：beta7 实测「窗口圆角有很明显的锯齿」收尾——锯齿是机制的错：beta3 起窗角靠 `CreateRoundRectRgn`+`SetWindowRgn` 自己切，而 Region 是二值掩码、没有抗锯齿。同窗口 A/B 实测（2000×1400、DPI 192、角部 44×44）证明带抗锯齿的路只剩 DWM：Region 态 46 色、边界 0→9 硬跳；清 Region 让 DWM 画之后 227 色、边界 1→3→4→6→8 渐层。所以形状改回 **DWM 优先、Region 只作 Win10 兜底**——前提是窗口带 `WS_THICKFRAME`（主窗为 Aero Snap 早已补上并接管 `WM_NCCALCSIZE`，beta2 失败的前提已不存在），并把「能不能被 DWM 画」写成可判条件（Win11 + 系统框样式），不靠 Set 成功自证。代价：DWM 只有 `ROUND`(8)/`ROUNDSMALL`(4) 两档，外框半径由 A12/B8/C18 改成 A8/B4/C8，同心链随之重算（A/C 卡片档 8→4）；设置窗保留 `WS_THICKFRAME` 并接管非客户区与 `WM_NCHITTEST`，与主窗一起拿到平滑圆角。新增单测 `tst_surface`（机制判据）、机侧判据 `tools/qa/capture_window_corner.ps1`（判据落在因果上：装了 Region 判硬边、没装 Region 且 DWM 偏好为 `ROUND`/`ROUNDSMALL` 判抗锯齿；角部像素读数只作旁证，它随窗面内容变），D8 改为「外框档必须与 `SystemChrome.h` 常量同值」。配置向后兼容，无迁移。
- **4.9.0-beta7 已于 2026-12-29 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：beta4 实测「右键菜单完全没做」收尾——菜单从 Controls 默认 `Menu`（只换了底色）换成自绘 `ContextMenu`：行高/内距/悬停/勾选位/分隔线/子菜单箭头各只有一个来源，勾号与 `›` 自绘不依赖图标与字体；整表上限取「窗口剩余高度」与「`menuMaxRows`×`rowH`=480（16 行）」两者较小值并可滚动，再裁到整行边界（35 项全展开约 1100px，原先 900 高的窗口里「截图/设置/退出」落在窗外点不到；只夹窗口高度时菜单会顶满整窗、与光标脱钩；不裁整行时最后一行被切一半），打开位置按 x/y 各自钳进窗口；危险项（退出 / 从队列移除）平时红字、指到才红底。队列行补行级右键（播放此项 / 上移 / 下移 / 从队列移除，首末两行相应置灰），媒体库行级右键另立挂账。新增门禁 `check_context_menu.py`（G1～G4：唯一实现 / 结构完整 / 高度口径 / 动作已登记，6/6 注入会红）。另修三处基础设施：`check_layers.py` 把注释当代码判（连红 10 个提交）、QML 内容改动不触发 rcc （打包险些带上旧界面，现在构建前比时间戳、源头更新就删掉过期 `qrc_app_resources.cpp` 逼 rcc 重跑）、`ContextMenu` 的 `tokens` 声明由 `QtObject` 改为 `Tokens`（`QtObject` 让 qmllint 把 11 处 `tokens.x` 判成 missing-property，Windows CI 的 QML 静态门禁因此报结构性错误 1 条，改后为 0）。配置向后兼容，无迁移。新增令牌 `menuW`=264、`menuMaxRows`=16。
- **4.9.0-beta6 已于 2026-12-29 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：beta4 实测「播放列表的显示逻辑也需要优化」收尾——队列在只有一个来源目录时不再切段（组头不再白吃一行、第一集回到列表顶端），行名与「最近打开」由中省略改右省略（剧集靠尾部集号区分，中省略正好挖掉区分点），真被截断时悬停出全名；当前项换人后列表自动跟随滚动（自动下一集不再是「高亮行在视口外」）。新增门禁 check_queue_rows.py（G1～G5，5/5 注入会红）。配置向后兼容，无迁移。
- **4.9.0-beta5 已于 2026-12-28 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：beta4 实测「按键高亮做得很粗糙」收尾——焦点环从「各控件拿 activeFocus 改自己的描边」改成独立的 `FocusRing` 叠层：只在键盘输入后出现（指针一按下就撤环，鼠标点过的键不再常挂 2px 强调环），淡入淡出、不再和控件自身描边抢同一条边；窗控三键补悬停过渡与按下态，与图标按钮同一手感。新增门禁 `check_focus_ring.py`（F1～F5，5/5 注入会红）。配置向后兼容，无迁移。
- **4.9.0-beta4 已于 2026-12-28 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：beta3 实测「浮起卡片的面板四角看着是直角」收尾——卡片与窗缘的缝由 spaceM(8) 收到 spaceXS(4)，卡片圆角按同心关系随之放大到 A 8 / B 4 / C 14（缝窄了圆角才看得见），Dock.chromeReserve 同步同值；新增门禁 Q3b，断言「缝、圆角、让位」三处同一 token。贴窗缘档不变（右两角仍是窗口同心圆角）。配置向后兼容，无迁移。
- **4.9.0-beta3 已于 2026-12-28 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：窗口圆角改成**自己切**（关 DWM 圆角、按窗口圆角 × DPR 装 Region），读回由「DWM 偏好」改成真实 Region 四角读数；右侧播放队列面板外框改「borderStrong 环 + 内面内缩 stroke」，卡片档与贴窗缘档同一口径，贴窗缘时右两角 = 窗口同心圆角，T-76 那条独立左线退场。配置向后兼容，无迁移。
- **4.9.0-beta2 已于 2026-12-28 打包**（本机 NSIS + zip，供另一台机实测；未发 tag）：4.9.0-beta1 实测三条 UI 缺陷收尾——右侧面板让位时窗口右下/右上角变直角（单窗后仍残留双窗时代的 squareRight Region 补丁）、A 皮肤队列面板左缘描边被裁、切 C 皮肤设置窗退化成 560×452 导致右侧控件被裁。三处均落到门禁，新增 check_settings_geometry.py。配置向后兼容，无迁移。
- **4.9.0-beta1 已于 2026-12-28 打包**（本机 NSIS + zip，未发 tag）：播放面从「第二个顶层原生窗」改为同一窗口的场景图渲染（mpv_render_context → QQuickFramebufferObject），根治拖窗撕裂与右侧面板透底。代价：WGL 下 d3d11va 建不出设备，Windows 非 NVIDIA 机器回落软解。
- **1.7.1 已于 2026-12-21 收口**：1.7.0 之后的界面收口补丁——C 抽屉下的窗控取色、字幕预览底板与描边口径、窄窗海报列预算、设置行对齐，五项缺陷一次修完。配置向后兼容，无迁移。

- **1.8.0 已于 2026-12-21 收口**：界面版本——矮窗（窗口高 < 520）三皮肤常驻 chrome 一起压一档（B 技术条让位 + 控制条 52→44、A 双行条 86→64、C 胶囊 62→44），B 检查器与媒体库面板边界跟随矮窗；B 控制条是否补面板入口给出定论（不补，账本数字入标准）。配置向后兼容，无迁移。

- **1.9.0 已于 2026-12-22 收口**：功能版本——HDR 从「只能色调映射」补到「能直通、能自动算峰值」：新增 HDR 直通（`playback.hdrPassthrough`，mpv `target-colorspace-hint`）与自动计算峰值（`playback.hdrComputePeak`，mpv `hdr-compute-peak`），设置 → 播放页 HDR 段两行扩四行，右栏曲线说明改为按状态说话。两项默认关，等于 1.8.0 行为；配置向后兼容，无迁移。

- **1.10.0 已于 2026-12-22 收口**：功能版本——画面与声道一批补齐：裁切（四边百分比 → `video-crop`）、去色带三档（`deband`）、亮度 / 对比度 / 饱和度 / 伽马、目标色域与传输曲线（`target-prim` / `target-trc`）、声道布局 6 → 14 项、下混归一化（`audio-normalize-downmix`）。全部默认值等于 1.9.1 行为；配置向后兼容（新增 `playback.crop*` / `playback.deband` / `picture.*` / `audio.normalizeDownmix`），无迁移。FEATURE-GAP 汇总 52 / 1 / 4 / 3 → **54 / 2 / 1 / 3**。

## [1.10.0] - 2026-12-22

画面与声道补齐，配置向后兼容（新增 `playback.cropTop|cropBottom|cropLeft|cropRight`、`playback.deband`、`picture.brightness|contrast|saturation|gamma`、`picture.targetPrim|targetTrc`、`audio.normalizeDownmix`，缺省值等于旧行为），无迁移。完整说明见 `docs/release-notes/1.10.0.md`。

### 新增

- **画面裁切**（设置 → 播放 → 画面上/下/左/右，`playback.crop*` → mpv `video-crop`）：四边各按画面宽高的百分比裁 0–40%，用来删片源自带黑边或老片毛边。裁切只重划画面内容、不改窗口比例；四边全 0 即不裁。这是 mpv 的 per-file 选项，换片后按记忆自动重放，不用每次重设。
- **去色带**（设置 → 播放 → 去色带，`playback.deband` → mpv `deband`）：关 / 轻 / 中 / 强四档，三档对应固定的迭代次数、阈值与颗粒补偿组合。渐变天空、暗场里出现一圈圈色阶时开；强度越高去得越狠，代价是细节略糊。
- **画质微调四项**（设置 → 播放 → 亮度 / 对比度 / 饱和度 / 伽马，`picture.*` → mpv 同名属性）：各 −100…+100、每格 5、0 为原样，播放中即时预览。伽马只抬中间调，暗场发灰时比亮度更稳。
- **目标色域与传输曲线**（设置 → 播放 → 目标色域 / 传输曲线，`picture.targetPrim|targetTrc` → mpv `target-prim` / `target-trc`）：色域可选自动 / BT.709 / BT.2020 / DCI-P3 / Display-P3，曲线可选自动 / BT.1886 / sRGB / PQ / HLG。默认都是自动，只在广色域屏或 HDR 屏上出现偏色、发灰时手动指定。
- **声道布局 6 → 14 项**（设置 → 音频 → 声道，`audio.channels` → mpv `audio-channels`）：新增 3.0 / 4.0 / 四方声 / 5.0 / 5.1（侧环绕）/ 6.1 / 7.0 / 7.1（宽）。清单是逐项实测可写才列进来的。
- **下混归一化**（设置 → 音频 → 下混归一化，`audio.normalizeDownmix` → mpv `audio-normalize-downmix`）：默认关。把 5.1 / 7.1 压成立体声耳机听时打开，mpv 按功率归一而不是直接相加，避免人声一起就削波；上混与直出不受影响。

### 说明

- **全景声高度声道（5.1.2 / 5.1.4 / 7.1.2 / 7.1.4 / 9.1.6）本版做不了**：本版捆绑的 libmpv（mpv v0.42.0）对这些布局一律返回 `rc=-9`（unsupported format），写进去读回来还是上一个值。所以清单里不列、也不做「点了没反应」的假开关；实测脚本与结论见 `docs/release-notes/1.10.0.md`。
- **逐声道测试音仍未做**：它需要一份独立的音源，且不能跟当前播放抢同一个 mpv 实例（否则一测试就把正在看的片子顶掉），单独一批做。
- 裁切、去色带与色彩四项的**实际观感**（尤其是 HDR / 广色域屏上的目标色域与曲线）属真人验收，本版不发实机结论。

## [1.9.1] - 2026-12-22

字幕补齐 + 设置页收口，配置向后兼容（新增 `sub.secondaryDelay` / `sub.assColorCompat`，缺省值等于旧行为），无迁移。完整说明见 `docs/release-notes/1.9.1.md`。

### 新增

- **第二字幕独立延迟**（设置 → 字幕 → 第二字幕延迟，`sub.secondaryDelay` → mpv `secondary-sub-delay`）：范围 ±10s、步进 0.1s。第二条轨常是另一套译文或听障轨，与主字幕不同步时单独校时，不再被迫用主字幕延迟或干脆关掉。
- **ASS 颜色换算四档**（设置 → 字幕 → ASS 颜色换算，`sub.assColorCompat` → mpv `sub-ass-vsfilter-color-compat`）：不做换算 / 1080p（默认）/ 完整 / 强制 601。ASS 的 `\c` 颜色与画面明显不符时可直接换档，不必改片源。
- **ASS 渲染实拍证据入库**（`docs/evidence/ass-2026-12-22/`）：用 libmpv 直接渲染自带 `\pos`/`\c`/`\blur`/`\3c`/`\fad`/`\t` 的样片并截图，证明「跟随文件」档确实保留字幕组排版，「只要文字」档确实连位置一起丢。

### 修复

- **窄窗（约 560 宽）设置页内容溢出**：说明文字不换行、越过卡片右缘，右侧「参数」列被推出窗口。原因是长文本的隐式宽度被布局当成整页最小宽（实测 642 > 内容区 520），一行文案就能把整页撑宽；现在所有换行文本与设置行都显式允许被压窄，窄窗下正常换行与折行。
- **设置页页签宽度计算刷 `Binding loop detected` 警告**：改为量一次、算一次、赋值一次，日志不再刷绑定环。
- **英文「关于」页把换行显示成字面 `\n`**（配置 / 日志 / 崩溃三行挤成一行）：修正英文翻译文件里的转义。
- **英文「关于」页更新区一行过宽**：「当前版本 / 上次检查 / 两个按钮」在窄窗下按省略号收尾，不再顶宽整页。

### 说明

- `sub-ass-vsfilter-blur-compat` 在本版捆绑的 libmpv（mpv v0.42.0）中**已被上游移除**，写入会报 `property not found`。所以只暴露颜色换算一档，不做一个点了没反应的「模糊近似」开关；实测记录见 `docs/evidence/ass-2026-12-22/README.md`。

### 工程

- `--ui-size` 现在同时决定设置页抓图尺寸。此前它只作用于主窗，设置页走另一条链路读 `PALUNE_SHOT_SETTINGS_WIDTH/HEIGHT`，于是 `--ui-size 560x760` 会静默输出 1020×660 的图——「窄窗无溢出」的证据其实是满宽图。命令行值现在同步进这两个环境变量（环境变量仍优先）。
- 打包脚本 `tools/release/package_windows.ps1` 在 pwsh 下能跑完：`Get-Command python` 返回别名时没有 `.Source`，原来会直接抛错中断安装树依赖门禁。

## [1.9.0] - 2026-12-22

HDR 直通与峰值控制，配置向后兼容，无迁移。FEATURE-GAP 汇总 51 / 2 / 4 / 3（§1.3 转「已有且可用」）。完整说明见 `docs/release-notes/1.9.0.md`。

### 新增

- **HDR 直通**：把 HDR 原始信号交给显示链，由系统 / 显卡决定是否进 HDR 输出；显示器不支持 HDR 时不生效，画面仍按色调映射参数处理。写 mpv `target-colorspace-hint`。
- **自动计算峰值**：按画面实时亮度算峰值，比固定值准、多耗一点显卡；关闭时用「映射目标峰值」。写 mpv `hdr-compute-peak`。

### 修复

- **设置 → 播放的右栏曲线一直在说「目标峰值 N nits，即时生效」，与开关状态无关**。三种状态现在各有口径：直通开时说明「HDR 信号直出、这条曲线不参与」并把 EETF 曲线压到 45%（只做视觉降级，不新增控件）；自动峰值开时说「目标峰值按画面自动计算（当前 N nits）」；都关时口径不变。

### 工程

- `--m0-selftest` 与偏好探针的 mpv 读回清单加入 `target-colorspace-hint`、`hdr-compute-peak`；实测读回 `yes`，证据 `docs/evidence/hdr-passthrough-2026-12-22/`（三张设置页截图 + 读回值）。
- 英文翻译补 6 条（两行标签与说明、右栏三种状态口径），`.qm` 重编到 806 条。

## [1.8.0] - 2026-12-21

界面版本：矮窗形态（窗口高 < 520 三皮肤一起压档）+ B 面板入口定论。配置向后兼容，无迁移。

### 改进

- **矮窗（窗口高 < 520）三套皮肤的常驻 chrome 一起压一档**。改前 660×500 下 B 的顶栏 36 + 技术信息条 34 + 控制条 52 = 122px，占窗口高 24%，舞台只剩 378；窗口再压到 420 时 B 检查器的四项技术信息被裁到「速度 1x」半行，A 的悬浮媒体库卡片底压进控制条 24～46px。现在窗口高低于 520 时：B 的技术信息条整条让位（它与面板从不共存，本来就不该在矮窗里再吃 34px）、控制条 52 → 44；A 的双行控制条 86 → 64（进度条 24 + 主动作 32 + 上下各 4）、主动作按钮由 `ctrlHL` 降为 `ctrlH`；C 的胶囊 62 → 44、底距 24 → 12。只压高度档位，宽度行为与文案口径不变：B 检查器把四项技术信息改成 2×2 两行（文案仍只有一份）、媒体页标题矮窗单行省略、最近打开列表封顶 150；媒体库/队列面板的下边界跟着控制条走，悬浮媒体库卡片高度改为「窗口高 − 顶栏下沿 − 控制条上沿 − 间距」现算，不再用与 chrome 无关的固定 96。
- **B 控制条的媒体库/队列入口：定论为不补**。两枚入口自 1.7 起就在 B 的顶栏、同进同退且常显。660 宽下控制条可用宽只有 140，扣掉倍速与画面比例后剩 60，而面板入口要 72（音量 118、轨道 112 也都付不起）——要让它们进控制条，得先挤掉两枚真动作，再让轨道三枚也付不起。用两个真动作换两个同窗口已有的入口是净亏，故维持「B 的顶栏是这两枚的唯一归属，任何状态下同一入口只出现一处」。账本数字与判定写进 `docs/DESIGN-SYSTEM.md` §13.3 `P-01`。

### 工程

- **`subtitle_autoselect` 的等待预算从「空载耗时」改成「负载下最坏耗时」**。该用例原本等字幕轨 5s、等自动选中 5s、等关闭生效 3s；机器同时在跑门禁扫描（`check_version.py` 会 rglob 整个构建树）时，mpv 枚举内嵌字幕轨实测跨过 5s，于是出现「全量 `ctest` 稳定红、单独跑稳定绿」。现在改成 15s / 15s / 10s——仍是有界等待，自动选中真的失灵时照样红，只是不再把机器忙当成缺陷。

- 走查器新增 **U 链 9 格**（矮窗）：三主题各一对 660×560 对照 / 660×519 矮窗，加 660×420（检查器四项并两行）、660×519 + 悬浮媒体库（卡片不压控制条）、660×420 + C 抽屉媒体库（末排不压胶囊）。配套四条静态断言：三主题必须成对（只有半张图时规则被改回去也查不出来）、三套布局必须读 `tokens.bpShort`（禁止裸写阈值）、`LayoutB` 的技术条必须在 `denseChrome` 让位、U 链必须含「主题 C + 抽屉 + 高 ≤440」。实测控制条亮带 A 84→62、B 52→44、C 60→42。走查器等图同时改为两段式：先等日志 `windowsShown`（上限 150s），再等抓图点 delay + 25s——固定总秒数在慢机（实测 qtReady 25.6s / qmlLoaded 35.5s）会把正常场景判成「未拿到截图」。

- **英文翻译改回单一事实源，并把「改了没重编」变成门禁红**。此前 `tools/qa/gen_i18n.py` 号称从一张翻译表单源产出 `.ts`，实际表已落后 QML 171 条、直接跑就报错拒绝写入，`.ts` 早就只能手改——「生成器单源」是个假象，还让后来人误以为改文案要动脚本。现在正式废掉生成器（`tools/qa/gen_i18n.py` 删除，历史可从 git 取回）：`i18n/palune_en_US.ts` 就是唯一事实源，手改后统一跑 `python tools/i18n/build_qm.py` 编 `.qm`，脚本同时写一份同步戳 `i18n/palune_en_US.qm.stamp`（`.ts` 的 sha256、消息条数、`.qm` 的 sha256 与体积、用的哪个 `lrelease`）。`check_i18n.py` 新增第二条判据：戳里的 `.ts` 哈希必须等于当前 `.ts`、`.qm` 哈希必须等于当前 `.qm`，任何一头改了没重编就红。这条堵的是真实踩过的洞——`.qm` 入库、构建期不重新生成，旧版门禁只查「`.qm` 存在」，改完 `.ts` 忘了 `lrelease` 也能全绿，运行时新串没有英文。

## [1.7.1] - 2026-12-21

1.7.0 发布后的一轮界面收口，纯缺陷修复，配置不变。五项缺陷一次改完，另把海报列预算的两条不变量做成单测。

### 修复

- **浅色下 C 布局的窗控三键是深灰圆钮压在白抽屉上**。压画面的取色判定原来只看「有没有文件」，抽屉（宽 = 窗口 × 0.76）盖住右上角时三键本该落到界面档。挤压列不参与这条判定——三键已被右内距让进画面，本来就压着画面。修复后 660 与 1440 两档抽屉下都是界面档。
- **浅色下设置 → 字幕的字幕预览是白字压浅灰底**。两处预览底板（右栏 300 宽与页内 84 高）从界面底色改成固定的影片底色，与实机「字幕压在画面上」一致。
- **设置 → 字幕同一页出现两个描边数**。说明文字按内核生效值写 2.0px、设置行写 1.0，读起来像自相矛盾；现在说明文字取同一份设置值，「画面上的实际描边按 ×2 绘制」交给设置行 hint 说明。
- **660 窄窗（C 抽屉）的海报墙只剩 2 列 226 宽巨块**。列预算提炼成 `components/PosterGrid.js`：目标卡宽 168（挤压列 156）外再加一条卡宽 4/3 上限，超上限补一列。窄窗变 3 列 151 宽，1440 宽窗读数不变。
- **设置 → 媒体库「类型 / 登录方式」被一根撑杆顶到行两端**（1440 下相隔 900）。删掉中间撑杆，两组按令牌间距成组。

### 工程

- 海报列预算的两条不变量（窄窗加密、卡宽有上限）进 `tst_docklayout`，`ctest` 25 例。
- 走查器 Y 链 9 → 25 个场景（补设置五页、浅色迷你窗、C 抽屉窄窗），浅色一轮拍满 0 缺失。

## [1.7.0] - 2026-12-21

### 新增

- **浅色配色（1.7 起）**。改前只有一套深色：字号、间距、圆角都有令牌，颜色也是令牌，但 42 个语义色全是深色的固定值，所谓「主题」A / B / C 只是布局，三套共用同一批颜色。现在配色与布局正交——颜色有深 / 浅两套，布局仍是 A / B / C 三套，互不影响。设置 → 通用 → 外观新增「明暗」三档：**跟随系统**（默认，随系统深色/浅色自动切）、**浅色**、**深色**（tech `[ui] appearance`，缺省 `auto` 等于旧观感）。浅色值不是把深色反相：底色 `#eceef2`、卡片 `#ffffff`、正文 `#1b1f26`、强调色压深到 `#8a4a12`（原 `#e7b27c` 在浅底上只有 2.1:1）；舞台（没有画面时的主窗口）跟随界面明暗，有画面时保持黑场；压画面用的字与图标另立 `float*` 一族并保持深色底、浅字。图标体系同步改造：SVG 原是按深色背景定的浅色描边，浅色下会「消失」，新增 `components/TintedIcon.qml` 用 `MultiEffect` 按 `tokens.text` 给单色图标着色，`IconButton` 与队列里的两处裸 `Image` 全部改走它。门禁加三条：`D14` 每个非固定色令牌必须写深/浅两个值、`D15` 令牌外裸色（`value:` 行豁免）、`D16` 裸 `Image` 显示 `icons/` 单色图标判红；另加 `tools/qa/audit_contrast.py` 做 31 对配色的 WCAG 对比度审计（文字 4.5、控件 3.0、装饰 1.25 三档门槛），深浅两套全通过。规则写进 `docs/DESIGN-SYSTEM.md` §7.2，证据 `docs/evidence/light-theme-2026-12-21/`。

- **侧栏打开方式：悬浮 / 挤压**（设置 → 媒体库，tech `[ui] panelDock`，默认悬浮）。改前队列与媒体库的占位规则不一致：队列按高度让位（面板夹在顶栏与控制条之间），媒体库滑出栏按宽度让位（控制条被截到 x≈1420、右下留 84×352 空缺），同一皮肤里两个侧栏各说一套。现在两种关系都保留、由设置显式选择：**悬浮**＝面板浮在画面上，视频与控制条尺寸不变；**挤压**＝面板贴右缘成一整列（通高、无圆角描边、左缘 1px 分隔），视频画面与同一主题的常驻 chrome 一起左收。挤压对「贴右缘通高列」这种形态生效，不看皮肤：播放队列三主题都能成列；媒体库只有 A 是右侧常驻列（B 居中模态、C 抽屉），故库的挤压仅 A 生效，设置页 hint 里写明，不让开关静默失效。两档共用同一列宽（360 / 紧凑 240），换档不改变面板里能放多少东西。

- **设置页拆出「文件关联」（九页）**。改前 `设为默认播放器`、视频与音频两串关联格式（二十来条）都挤在「通用」页的「系统集成」段里，把外观、媒体库、紧凑模式、启动与关闭、诊断一路推到四十多行以下，改一个启动开关要滚两屏。现在这些一次性设定的格式清单单独成页「文件关联」，排在「通用」之后；「通用」只留每次启动都要看的开关与诊断。「系统集成」段仍留在通用页，只剩「系统媒体控制」一行。同时把页身份从序号改成稳定 key（`pageKeys` + `pageIndex()`）：以前在中间插一页，所有 `page === N` 判据整排错位（1.6.0 的「点存储打开媒体库」就是这么来的），现在判据与页序解耦，页签少一项或再插页都不牵动内容页。

- **设置页左栏改分组导航**。九页平铺已经到了「一屏看全」的极限，再加页就得靠找。现在左栏按三组排：**常用**（通用 / 播放 / 字幕 / 音频）、**内容与文件**（媒体库 / 文件关联）、**系统**（快捷键 / 存储 / 关于），组标题比页签小两级、只做分区不带交互。分组只改显示顺序，页身份仍是 `pageKeys` 索引，`PALUNE_SETTINGS_PAGE` 与深链口径不变；窄窗横向页签按同一分组摊平（不画组标题），宽窄两态顺序一致。导航列改顶对齐——分组后总高不再等于内容高，居中会把首项推到离标题栏很远处。
- **「系统集成」并进「启动与系统」**。该段只剩「系统媒体控制」一行（mac/Linux 上这一行还不可见，等于空标题）。现在媒体键与托盘、退出确认同一段：段名 `启动与关闭` → `启动与系统`，媒体控制行置段首，通用页少一个孤立段标题与两条分隔线。
- **设置页页签随语言自适应宽度**。改前左栏页签写死 118 宽，英文界面下 `File associations` 约 185 宽、不裁剪，直接压到右缘分隔线上。现在左栏宽取「最长页签标签 + 两侧内距」，并保证不低于 118；英文页签名同时收短为 `Associations`（自适应只兜个别语言略长，不给长标题腾位置，否则播放页的字幕预览栏被挤）。窄窗横向页签也改掉按项数均分：一行放得下就用最宽标签宽，放不下就排两行（560 下 9 页签为 5 + 4，关媒体库的 8 项仍一行），并给文字加省略号兜底——宁可截一项，也不让它压到隔壁项上。

- **迷你窗顶部信息带**。改前迷你窗只有「播放/暂停 + 进度 + 退出」三件套加两条时间码，看不出在放哪一个文件，队列里切到第几集也看不见；队列 > 1 时想换一集只能退出迷你回主窗。现在顶部多一条 32 高信息带：左边文件名（与队列、最近打开同一口径，按白名单剥视频后缀）、右边队列位置「2 / 3」与上一集 / 下一集两枚按钮（队列只有一项时这三项不出现，只留文件名）。它默认全透明，只在三个时机亮起来——刚进迷你、换片或切集（各 1.6s）、鼠标进窗（在窗内一直常亮，离开 2.5s 后淡出），所以该满的画面还是满的。底栏一个控件都没加：420 宽下 `SeekBar` 硬下限 240 加两枚 32 按钮与边距已经 336，再塞切集键就得把时间码压没。
- **`IconButton` 增加 `showToolTip`**。默认 true，行为不变；迷你窗那两枚切集键传 false——420×236 的窗里浮出的 tooltip 会直接盖住半个画面，而上一集 / 下一集是通用语义，没有歧义要解释。

- **播放队列行显示时长**。改前队列行只有标题，看不出这集是 3 分钟还是 45 分钟（对话框里能看，但要先右键）。现在行右端定宽 44 右对齐标出时长，数据取观看历史里那次播放的总时长：**只对播过的条目标，未播留空**——未播条目没有可信时长，为了一个数字去预扫描整个队列，换来的是打开队列变慢。时长从无到有也会立刻反映（`recordWatchProgress` 现在在「时长首次已知」时也发 `watchHistoryChanged`，此前只在条目数变化时发）。换算抽成 `qml/components/TimeText.js`（`m:ss` / `h:mm:ss`），媒体库行、右键菜单、队列三处共用一份，不再各写各的 `Math.floor`。
- **矮窗里媒体库只给海报墙**。660×500 这类窗口里库卡片高度 ≈ 312、chrome ≈ 300，列表只剩表头一行，末行读不全还不算，连「有内容」都看不出来。现在按窗口高度判（`tokens.breakpointShort` 520）：放不下列表就强制海报，并把这一态下的 chrome 压缩（收起类型筛选行、排序按钮、扫描计数行），内容区从「0 行可见」回到两格海报；「列表」chip 同时置灰并给 tooltip 说明原因，不让切换变成静默无效。窗口拉高过 520 自动恢复列表。

### 修改

- **舞台底色跟随明暗：浅色下整个窗口不再是黑底**。前两版浅色只把面板、设置页、卡片改浅，主窗口本身仍是写死 `Qt::black` 的视频承载面，实际观感是「白卡片浮在黑窗口上、窗控三键是三个黑点压白页」。现在舞台按内容面处理：**没有画面时与界面同明暗**（浅色 `#eceef2`），**有画面时永远是黑场**（视频黑边与字幕按深底设计，浅底会把画面框成发灰的相框）。窗控三键跟着「底下压的是什么」取色——压在画面上走原来的 `float*` 深底板，落在界面面上（空态、B 顶栏、C 无文件）改走主题色。启动遮罩同步分档，浅色冷启动不再先闪一屏白。对比度审计扩到 31 对（新增窗控字压舞台底、关闭键悬停字压 `danger`），深浅两套全过；走查器 Y 链扩到九个场景，补了深色控制条对照与 B / C 两套布局的浅色空态。
- **浅色二次调色：强调色不再三件套叠加**。第一版浅色把强调色同时用在描边、淡底和文字上（深棕 `#a45f1c` 描边 + 米色 `#f1e7dd` 底 + 棕字），白底上面整片米黄掺焦糖，看着「旧」而不是「浅」。现在分层：**墨**（`accent` `#8a4a12`，白底 6.8:1）只写字、画图标、填进度；**砂**（`accentSoft` / `accentFaint` / `accentBorder` 从琥珀 `#e6a253` 取透明度，不再从墨色取）只当底；**实心**（`chipActiveFill` / `chipActiveInk`）给选中项——筛选 chip、视图切换、设置左栏当前页在浅色下是实心墨棕 + 白字，深色仍是原来的淡金底 + 金字，观感不变。开关跟着改：浅色开态是实心墨棕轨 + 白钮，关态是浅灰轨 + 白钮（原来关态是灰钮压极浅轨道，像被禁用）。层次也补了一档：页面底 `#eceef2`、凹陷面 `#e6e9ee`，正文 `#1b1f26`、次级 `#5b6270`、最弱 `#767d89`，白卡片与页面底之间终于有可见的分界。对比度审计扩到 28 对（新增开/关滑块、选中底/字），深浅两套全过。

- **两种「不是你选的形态」合成一行说明**。矮窗回退海报、挤压回退悬浮，这两条原本各占一行；660 宽下第一行就被右缘省略，等于说了半句。现在拼成一行：「已按海报显示（窗口过矮）；已按悬浮显示（窗口不足）」——结论在前、原因在后，实测宽 ≈ 340 < 卡片内容宽 360，不省略。
- **快捷键页加筛选框**。动作表已经 40+ 条，平铺长表只能靠滚。现在页顶一个筛选框，按动作名 / 键位 / 分组做包含匹配，标题从「共 N 项」变成「N / 总数」，无匹配时给一行提示。样式与服务器地址框同源（`stateRest` 底、`radiusS`、聚焦 accent 描边）。
- **更新清单的英文说明不再写中文**。`tools/release/gen_manifest.py` 的 `notes.en` 此前直接复制中文 commit 标题，英文界面就显示一行中文。现在新增 `--notes-en`；不给时只在 `--notes` 是纯 ASCII 才照用，否则 `en` 只写 `Palune <version>`。
- **B 主题顶栏的面板入口同进同出**。改前「媒体库」带 `!compact`、「播放队列」没有：窗口压到紧凑断点（560）以下时，同一个导航组里媒体库入口消失、队列入口还在，用户只能靠「媒体库」那一枚重新找。现在两枚都由同一个条件决定（只受媒体库总开关约束）；A/C 的入口长在控制条上，仍随容量账本在窄窗收起——B 的入口在 36 高顶栏，宽度富余，不参与那本账。
- **「侧栏打开方式」的说明给出可预期的宽度**。原来只写「列要 352、画面还得剩 420」，用户算不出自己窗口多大才生效。现在写明「窗口宽度不足 780 时自动回到悬浮」，三个数由 `Dock.js` 的 `libraryMinColumn + libraryGap + libraryMinVideo` 拼出来，不写死，改门槛时说明会跟着变。

- **迷你窗不再显示续播提示**。该胶囊的锚点在画面正中，而迷你窗只有 236 高，它和「迷你模式：Esc 或再按一次退出」那枚提示会叠在一起、把画面中心整块吃掉。迷你窗也不是做「从头还是接着放」决策的地方，那个选择回主窗做；进度本身仍照常从上次位置继续。
- **迷你信息带的悬停判据改成「鼠标在窗内」**。改前续期信号是 `HoverHandler.onPointChanged`，等于按「鼠标有没有动」计时：指针停在切集键上不动 2.5s，信息带照样淡出，而按钮 `enabled` 绑的是 `opacity > 0.5`，于是按钮明明在眼前却点不动，得晃一下鼠标才活过来。现在悬停状态由 `onHoveredChanged` 单源写进 `miniShell.hovered`，在窗内就 `hideTimer.stop()` 且不再排期，离开才按 `holdMs` 起表；`onPointChanged` 已删，亮相时长同时提成 `miniHead.flashMs`（1.6s）。配套新增走查钩子 `PALUNE_SHOT_MINI_HOVER=1`：只把「鼠标在窗内」这一项输入钉成 true，`hideTimer` 仍走真实规则，用来拍「悬停不淡出」的证据（CLI 没有鼠标注入，本机 `SetCursorPos`/`EnumWindows` 也够不到 Palune 的窗口）。
- **动效时长与曲线归一**。改前 QML 里散着 120 / 130 / 150 / 200 / 900 / 1100 六个时长与裸 `Easing.OutQuad` / `InOutQuad`，同一类动作在不同页面快慢不一（海报淡入 150、遮罩淡出 130、开关滑块 120，三种手感）。现在按语义收成两组令牌：状态组 `durationFast 120` / `durationNormal 220` / `durationSlow 320` + `easingStandard`（OutCubic），循环组 `durationPulse 900`（骨架、未知进度）+ `easingPulse`（InOutQuad）、`durationSweep 1100`（启动遮罩横扫）+ `easingSweep`（Linear）。数值沿用各处的原有取值，没有靠调快慢来「优化手感」；改动点 9 处：媒体库海报淡入与骨架脉冲、启动遮罩状态行 / 横扫条 / 淡出、设置页扫描进度条与未知进度脉冲、图标按钮与开关的补强曲线。
- **挤压档顶栏随画面收窄**。改前挤压时顶栏仍占满窗口宽，窗口按钮浮在侧栏列上：A 主题媒体库档因为层级在上还能看清，队列档被面板背景压成几乎不可见——同一控件两种可读性。现在挤压档顶栏 `rightMargin` 让出列宽，窗口按钮停在画面右缘。
- **挤压档在 B / C 上不再「画面缩了、面板还是浮窗」**。改前让位判定有两份：主窗按「队列打开 + 挤压」就给画面下发右侧内缩，而队列面板自己多一道 `themeId === "A"`，于是 B/C 选了挤压、开队列时画面缩 360、面板仍浮在画面上，右缘留一条空带（1.0.1 记过同类空带）。现在判定收进 `qml/components/Dock.js` 一份（`squeezePanel` / `columnWidth` / `chromeReserve`），队列三主题都能成列，B 的顶栏、控制条与技术条容量、C 的文件名胶囊、控制条胶囊与右上窗控都按列宽让位（C 的胶囊整体左移半个列宽，仍居中于画面）；顺带删掉 `libraryDockReserve` 与 `dockSqueezeReserveAt` 两个已无人读的「第二写者」。
- **面板顶/底预留收进令牌函数**。队列原来的 70 / 94 是面板内字面量，A 主题实际因此压进顶栏 14px；改为 `tokens.dockTopAt(themeId)` / `dockBottomAt(themeId)`（A 92 / 94，B 70 / 58，C 86 / 86），队列与库共用一份。
- **媒体库的两种让位进走查器**。此前队列三主题各两档都在 D 链里，库只有两张人工图，`LibraryPanel` 的 `squeezeRail` / `railColumnWidth` 改了也没有断言会红。现在 D 链补齐：A 的库挤压 / 悬浮两档，外加 B、C 各一张「选了挤压仍打开媒体库」的图——后两张是设计口径的反证（库在 B 是居中模态、C 是抽屉，按设计不让位），用来挡住以后把这当成缺陷改回去。覆盖断言与队列那两条并列，跑任何 `-Only` 都会先过。

- **主窗空态改两级入口**。改前是四个等权胶囊按钮并排（打开文件 / 打开文件夹 / 设置 / 媒体库），第一屏看不出哪一个是下一步。现在一级只有两个：打开文件（唯一带主色描边）/ 打开文件夹；媒体库与设置降为新组件 `LinkButton`（无底板无描边，命中区 34 ≥ 32）。二级入口只有一枚时（库总开关关掉）仍居中。空态说明句与续播行元信息字号从 10 提到 11。
- **播放队列条目重排**。当前项改由左侧 2px 主色标记条 + 主色标题 + 播放图标表示，不再把「▶ 」拼进标题（前缀会让当前行整行右移、行首参差）；播放图标占常驻槽位，标题左缘对齐；行高 44（裸值）→ `rowHL` 34，组头与「最近打开」统一 `rowH` 30。
- **列表文件名单一显示口径**。队列、最近打开、空态「继续上次」都走 `qml/components/NameText.js::displayName()`，按白名单剥视频后缀（`S01E01.1080p` 里的点保留）。改前同一屏会出现「继续上次 base.mkv」与队列里「第 01 集-开场」两种写法。
- **媒体库空态**：「或把文件夹拖到这里」不再挂在按钮行末尾（读起来像「粘贴路径」的尾巴），单独成一行居中。

- **控制条按三段归位（B / C）**。改前同一套控件在三个皮肤里顺序不同：B 把进度条摆在整行最左、播放键在它右边（时间码顶到屏幕左边缘）；C 把音量条夹在进度条与倍速之间，两条滑杆一前一后读起来像时间轴断了一截又续上。现在只认三段：左＝传输族（播放 → 后退 → 前进 → 音量 → 静音）、中＝进度与时间（吃剩余宽度）、右＝视图与窗口（倍速 → 画面比例 → 音轨 → 字幕 → 章节 →［媒体库 → 队列］→ 设置 → 全屏）。A 本来就是基准形态（进度独占首行，第二行传输族 + 弹簧 + 视图组），未动；B/C 按此归位。容量规则不变，窄窗仍是同一套后进先出收起。
- **时间码等宽改成跨平台令牌**。改前 `tokens.fontMono` 只写了 `"Consolas"`——Windows 有、mac/Linux 没有，Qt 找不到就静默回落比例字体，同一个时间码在别人机器上会左右抖（本机看不出）；B 的技术信息条另有 3 处硬编码 `font.family: "Consolas"`，同一条里六栏两种字体族。现在族名只在 Tokens.qml 写一次并按平台取（Consolas / Menlo / DejaVu Sans Mono），信息条整条走 `tokens.fontMono`。

- **控制条热区单源化 + 走查钉输入收成统一入口**。改前 `chromeHideTimer` 直接读 `HoverHandler.hovered`，热区 Item 上没有可被钉住的属性——那种写法下「钉住悬停」只能钉住一处、另一处照旧，表现为规则时灵时不灵。现在热区自己持有 `hoveredRaw`（Handler 写）与只读 `hovered`（`hoverLocked || hoveredRaw`），计时器与亮相逻辑都读它，与迷你壳同一形状。同时把两个一次性钩子收进统一入口 `PALUNE_SHOT_PIN=<token>[,<token>]`（QML 侧 `win.shotPin(token)`，大小写不敏感、逐项 trim），`mini-info` / `mini-hover` 两个 token 与旧的 `PALUNE_SHOT_MINI_INFO` / `PALUNE_SHOT_MINI_HOVER` 等价，旧变量保留为别名。另新增 `PALUNE_SHOT_CHROME=auto`：抓图流程为了不让证据被拍空，会在抓图前强制 `setChromeVisible(true)`，这条强制会连「显隐规则本身」一起盖掉——不开这个开关，无论鼠标在不在热区、计时器怎么走，抓出来一律是常显版（此前所有「播放中」证据图都是常显版，原因就在这里）。

- **钉住的窗口尺寸改成终局（并固化控制条显隐走查）**。改前 `--ui-size` / `setWindowSize` 与「贴合视频比例」是一场竞速：后者按 150ms 重试等 mpv 的 `video-params`，谁后跑完谁是最终高度。实测同一条命令两次证据一次 1440×900、一次 1440×809（16:9 视频把高度贴合掉了），两张对照根本不可比。现在钉过尺寸就置 `WindowController::m_sizePinned`，后续贴合直接放弃——显式钉住的几何不被异步逻辑改写。另把控制条显隐固化进走查 `T 控制条显隐` 链：三个主题各一对（`T1/T3/T5-钉住热区` 与 `T2/T4/T6-静置隐藏`），都带 `PALUNE_SHOT_CHROME=auto`，配四道锁（逐主题场景表断言、源码里 `forceChrome` 静态锁、像素差异判据、静置那张必须整窗全暗 ≤0.02% 亮像素），此前「这条规则没人拍过、拍了也拍不出差异」的漏洞就此堵上；B 的三层 chrome（信息卡 + 技术信息条 + 控制条）与 C 的胶囊式控制条实测都能收干净，三张静置图 SHA256 相同。

### 修复

- **媒体库列表的列不再被面板右缘切掉，也不再被压成一个省略号**。列预算原来在表头与行里各写一次，是「名称吃剩下的」两串魔法数（`railMode ? 118 : 324`）：118 声称给「格式 52 + 大小 76」留位，可两列之间还有两道 8 的间距，实际要 144，于是 A 的挤压列与滑出栏（352）里「大小时长」这列被面板右缘切掉一截；324 又在 C 的窄窗抽屉（501）里把名称列压到 25，整列只剩一个「…」。现在预算只留一份 `qml/components/ListColumns.js`：名称先保底（宽形态 140 / 窄列 120），再按格式、大小时长、修改日期、目录依次放，放不下的整列不显示（表头与行同时消失，不留空槽）。实测 A·挤压 352 里为 预览 96 / 名称 164 / 格式 52，C·660 抽屉里名称从 25 回到 205 且四列全可读。证据 `docs/evidence/list-columns-2026-12-20/`。

- **媒体库的挤压列宽不再套用队列的 240/300**。队列是浮窗，列宽按窗口夹取；媒体库是列表，列宽按「装得下」算（352），且让位后画面还得剩 420。两条任一不满足就回退悬浮，设置页 hint 写明。改前 660 宽窗口里按队列语义取 240，媒体库工具行（两排筛选胶囊 + 三个按钮）整条溢出到窗口右缘之外，「最近」「重新扫描」「格式」都被切断。列宽与判定仍只有一份：`Dock.js` 的 `panelColumn()` 出列宽、`squeezePanel()` 收不收。

- **C 主题打开媒体库时收起左上文件名胶囊**。抽屉宽 = 窗口 × 0.76、左缘落在画面里，而胶囊最宽 392，任何实用窗宽下都会撞上抽屉标题——660 窄窗实测「媒体库」被文件名压住一半。抽屉盖住画面时那条信息本来也没有价值，直接让位。

- **C 的媒体库抽屉末行不再被控制条胶囊压住**。改前 C 的库是全高抽屉，控制条胶囊画在它上层，抽屉内容一直铺到窗口底边（实测内容底边 876，胶囊上沿 814），滚到底的最后两三行永远在胶囊底下——读不到，也点不到。现在抽屉内容按 `tokens.capsuleBandAt(compact)`（非紧凑 = `capsuleHeight + space3XL` = 86）加 `spaceL` 收底：内容底边 802、胶囊上沿 814、间隙 12，末行完整可读。让位是常量，不做「胶囊静置隐藏了就回收内距」——控制条显隐只认静置计时，回收会让列表在 2.5s 后整块下跳；没有文件在播时 C 本来就不画胶囊，这时不留那条空带。证据 `docs/evidence/drawer-capsule-2026-12-20/`。

- **媒体库的让位取证补到 C 的两档 + 造数夹具**。C 的抽屉两档不改面板宽度，差的是「抽屉内容有没有让开胶囊」，只有一张图时那条底内距是多是少都看不出来，所以走查器新增 `D11-库C悬浮`（D 链 10 → 11 场景），断言从「B/C 各一张挤压」改为「B 一张挤压反证 + C 挤压/悬浮成对」，并加一条静态锁：`LibraryPanel` 的抽屉底内距必须走 `Tokens.capsuleBandAt`。为此新增取证钩子 `PALUNE_SHOT_SEED_LIBRARY=<目录>`（把目录加进媒体库并起扫描）与夹具脚本 `tools/qa/make_library_fixture.ps1`（40 条同构条目）：空库拍出来永远是一屏居中空态，列表压根没铺到底，这类「末尾被压住」的问题在空库上不存在。

- **同一副抽屉的列表视图也补上取证**。媒体库有两种形态（海报墙 / 列表，`library.viewMode` 是持久化项），此前 D10/D11 只拍海报墙，列表视图等于没人看过——而列表被压住的观感完全不是一回事：海报墙是「少了半张卡」，列表是「末行读不全、下一行的标题从胶囊底下透出来」。新增 `D12-库C列表挤压` / `D13-库C列表悬浮`（D 链 11 → 13，`SeedSettings` 种 `library.viewMode = list`），断言加一条「C 必须有列表视图的两档」。实测：改前行卡铺到 872，与胶囊上沿 814 重叠 58，第 10 行标题直接压在胶囊里；改后内容底边 801.5、间隙 12.5，与海报墙同读数。证据 `docs/evidence/drawer-capsule-list-2026-12-20/`。

> 本轮为界面打磨第一批 + 侧栏占位统一 + 动效归一 + 控制条解剖 + 设置页拆页 + 迷你窗信息密度 + 控制条显隐取证（已固化进走查 T 链），未发版；规则见 `docs/DESIGN-SYSTEM.md` §6 / §13.4 / §13.5 / §13.6 / §11.1e / §11.1f / §11.1g / §11.1h / §9（D13），证据见 `docs/evidence/ui-polish-2026-12-20/`、`docs/evidence/dock-modes-2026-12-20/`、`docs/evidence/controlbar-anatomy-2026-12-20/`、`docs/evidence/settings-pages-2026-12-20/`、`docs/evidence/mini-info-2026-12-20/`、`docs/evidence/chrome-hover-2026-12-20/`、`docs/evidence/drawer-capsule-2026-12-20/` 与 `docs/evidence/drawer-capsule-list-2026-12-20/`。

## [1.6.0] - 2026-12-20

### 新增

- **循环播放**。右键菜单新增「循环播放」子菜单（关 / 单个文件 / 整个队列），设置页「播放行为」区同步一行，动作 `toggleLoop`（默认 `L`）可自定义键位。三档语义写进 `src/mpv/LoopMode.h`：只有「单个文件」档、或「整个队列」档但队列只剩一项时才写 `loop-file=inf`——统一在任何档位都开 `loop-file` 会让队列卡在同一集上永远走不动；「整个队列」的换集由 `WindowController` 在 `end-file` 里回到队列首项完成。`loop-file` 的写入收敛成 `applyLoopToPlayer()` 一处，队列变化与设置变化都走它。
- **跳片头 / 片尾**。设置页可配「跳过片头秒数」与「跳片尾秒数」（0–600，步进 15，0 = 不跳），对应动作 `skipIntro`（`I`）与 `skipOutro`（`Shift+I`），右键菜单同样两项。只做手动跳，不自动跳：判定逻辑抽成 `src/mpv/SkipWindow.h::computeSkip`，四类不该跳的理由（时长未知 / 未配置 / 目标点贴边 / 已过目标点）各自返回原因，提示文案按原因区分，不再出现「按了没反应但不知道为什么」。已过目标点带 1 秒容差，避免差一格时把人往回拖。
- **迷你模式**。动作 `toggleMiniMode`（`Ctrl+Shift+M`）、右键菜单与 Esc 都可进出。迷你态不新开顶层窗：mpv 只有一个渲染目标，另起一路 vo 要重新同步音频与字幕，切换还会重建播放器，所以改为同一对原生窗换壳——记下主窗几何与置顶态，套 420×236 小窗（默认贴主窗所在屏幕右下角），壳层只留 24px 拖拽带 + 播放/暂停 + 进度 + 退出。迷你几何单独存 `ui.mini*`，不覆盖主窗几何。

### 变更

- **迷你态下窗口内缩按 0 生效**。B 主题打开左检查器时视频会右缩 344px，420 宽的迷你窗会只剩一条竖条；现在保留请求值，只在 `m_miniMode` 时按 0 计算，退出迷你自动恢复真实内缩（`WindowController` 的 `insetLeft/Top/Right/Bottom`）。
- **动作表 63 → 67**，`--m2-actions` 三主题焦点链各 15 项，`qml/shell/action_map.json` 的 optional 段同步四项。

### 修复

- **`Main.qml` 缺 `QtQuick.Layouts` 导入**。新增迷你壳层用了 `RowLayout`，`--qml-check` 直接报 `RowLayout is not a type`；补导入后 30 个 QML 文件全部通过。
- **1 秒片头永远不会生效**。「已过目标点」的 1 秒容差在 position=0 时把 1 秒片头也算成"已到达"，现在容差只在 position > 0 时生效（刚开播按跳过片头是正常用法）。
- **`tst_actions` 里写死的动作总数 63**。动作表增到 67 后，清构建的 CI（Linux / macOS / 覆盖率三作业）同一个用例直接红；本机因为增量构建没重链 `tst_actions.exe`（旧 exe 里连旧注册表一起编进去）反而全绿。改为「表非空 + id 唯一 + 每条有中英文与三平台键位」，不再依赖具体条数。

## [1.5.1] - 2026-12-20

### 修复

- **控制条图标按钮只能用鼠标点**。`qml/components/IconButton.qml` 少了 `activeFocusOnTab`，而 `PillButton` 有——同一类「带动作 ID 的控件」，一个有焦点链一个没有。后果是键盘用户按 Tab 只能在少数 PillButton 之间循环，播放/静音/快退/全屏这些最常用的按钮一个都到不了。现在两处同口径（`activeFocusOnTab: restorable`），单主题焦点链从 1 项恢复到 13 项。

### 变更

- **直播断流的处置判定抽成纯函数**（`src/mpv/LiveRetry.h::liveRetryDecision`）。原先这段判断长在 `WindowController` 的 `endFile` 回调里，只有把真机直播拔网线才验得到，于是「断流提示」长期只有一张没归档的截图。现在「点播出错不重连 / eof 不算断流 / 前两次重连 / 第三次放弃 / 放弃后不再绕回」由 `tst_live_detection` 三例钉住，窗口侧只管发提示与重开地址。
- **`--m2-actions` 断言不再写死动作数**。上一轮把 `registry.count() == 47` 写在断言里，动作加到 63 之后整条用例常年 FAIL；「有几个动作没默认键」也不该算失败（队列清空/存盘/载入、菜单类、方向复位本来就不占键）。判据改为「有键的动作都能解析回自己 + 每个动作都能被分发 + 三条键盘用例」，并把每次按键真的分发了哪些动作记进报告，主题没换时能分清是键没到还是主题没切。
- 「Tab 到控件再回车」的用例不再固定按 3 次 Tab，改为沿焦点链找到第一个带动作 ID 的控件，找不到就判失败（旧写法在按钮不进链时只会停在一个无动作的控件上，报不出根因）。

## [1.5.0] - 2026-12-20

### 新增

- **直播流识别**。网络源分直播与点播两条语义，不再一律当点播处理：
  - 判定口径（`src/mpv/LiveDetection.h`）：本地文件永不直播；`seekable=0` 或 `partially-seekable=1` 直接判直播；`duration` 播放中持续增长判直播；其余按 `duration` 有无兜底。mpv 报 `core-idle`（还没真正拉流）时不判直播。
  - HLS 直播实测 `seekable=1`、`partially-seekable=0`，唯一稳定信号是「`duration` 在长」（实测 49.88 → 55.99 持续增长），所以这一条是主判据而不是兜底。
  - 进度条：直播态右侧标签显示「直播」并上 accent 色，不显示总时长；拖拽与手型光标禁用（直播没有可 seek 的区间）。
- **直播断线自动重连**。直播态下 mpv 报非正常结束且地址是网络源时，提示「直播中断，正在重连（1/2）」并在 2 秒后重开同一地址；两次不成改提示「直播已断开，自动重连两次没有成功；可以重新打开这个地址」。重连成功或换源都会清掉提示与计数。
- **macOS 文档类型声明**。`packaging/macos/Info.plist.in` 补 `CFBundleDocumentTypes`（18 个扩展名，与 `MediaSuffixes.h` 对齐）与四条 `UTImportedTypeDeclarations`（mkv / mka / webm / flac），`LSHandlerRank=Alternate`——写进「打开方式」，不抢系统默认。

### 修复

- **命令行与协议链接打不开网络地址**。`--open` 与 `palune://play?url=` 之前无条件套 `QUrl::fromLocalFile`，`https://…` 被拼成 `file:///https:/…`，mpv 打不开、界面停在空态。现在含 `://` 的地址按 URL 直传。
- **空态启动遮罩残留**。遮罩的「PALUNE / 正在准备…」在一次性的 60ms 定时器里淡出，而 `visible` 依赖异步落地的 backdrop 设置——定时器早退后遮罩被重新挂上就再也不会消失，空态卡片上会永久压着半透明字。改成 150ms 轮询 + 启动满 1.5 秒判据：真要播的文件那时已经进来，还没文件就是空态，直接淡出。

### 变更

- 版本号 `1.4.0` → `1.5.0`；`isLiveSource()` 五参签名（新增 `partially-seekable` 与 `duration` 增长两个输入）由 `tst_live_detection` 九例覆盖。

## [1.4.0] - 2026-12-20

### 新增

- **系统媒体控制补齐 macOS 与 Linux**。1.3.0 只在 Windows 上有媒体控制，非 Windows 上设置页那行不显示。现在三平台同一个开关、同一套语义：
  - **macOS（Now Playing）**：`MPNowPlayingInfoCenter` 写片名、副标题、总时长、当前位置与播放态，`MPRemoteCommandCenter` 挂播放/暂停/切换/停止/上一集/下一集/拖进度七个远端命令。控制中心、锁屏、AirPods 双击与妙控键盘的媒体键都在这个通道上。
  - **Linux（MPRIS2）**：注册 `org.mpris.MediaPlayer2.palune` 服务，路径 `/org/mpris/MediaPlayer2` 上带 `org.mpris.MediaPlayer2` 与 `...Player` 两个接口。KDE/GNOME 媒体面板、锁屏部件、蓝牙耳机按键、`playerctl` 都走这里；Wayland 上没有「抢全局热键」这条路，MPRIS 是唯一正解。
  - **语义对齐**：没在播片时系统面板显示「无曲目」而不是空标题；关掉开关系统侧整个播放器消失、媒体键交还上一个播放器，重开即回来；没有上一集/下一集时按钮置灰（`CanGoNext`/`CanGoPrevious`）；副标题在 macOS 落 artist、在 Linux 落 `xesam:artist`——面板只有两行可显示，位置对齐比字段名重要。
  - **不刷屏**：位置不参与 `PropertiesChanged`（按规范由客户端自己推算），只有元数据、播放态、能力变化才发通知，避免面板每秒重绘。
  - 设置页文案从「音量浮层与锁屏卡片」改成「系统媒体面板与锁屏卡片」，三平台通用。

### 内部

- **`--smtc-probe` 更名 `--media-controls-probe`**（旧名保留为别名），断言全部改成中性命名，三平台跑同一份：会话建立 → 元数据/状态/时间轴写进去 → **从系统侧读回**（Windows 会话管理器 / macOS `nowPlayingInfo` / Linux 第二条 D-Bus 连接）→ 按钮打到播放器 → 拖进度生效 → 关开关系统侧消失 → 重开恢复。Linux 多一条 `systemChannelPlayPauseReachesPlayer`：第二条连接真的过总线发一次 `PlayPause`。
- 报告新增诊断字段：`diagnostics`（Linux 报总线 introspection 里真实存在的接口）、`systemChannel`（系统通道那次调用的结果与错误）、`playerDuration` / `durationWaitTimedOut`；`seek` 段在拿不到时长时判红，不再拿「目标 0 秒」冒充通过。
- CI 新增「系统媒体控制探针（macOS / Linux）」与报告 artifact；Linux 用 `dbus-run-session` 起真实 session bus，无声卡无 GPU 的 runner 上设 `PALUNE_MPV_AO=null` / `PALUNE_MPV_VO=null`，否则 mpv 的 `ao` 初始化失败会把文件整体中止、时长恒 0。
- 后端拆成 facade（`SystemMediaControls`）+ `SmcBackend` 抽象（`SystemMediaControls_p.h`）+ 四个平台实现：`_win.cpp`、`_mac.mm`、`_linux.cpp`，另加缺 QtDBus 时的退化分支。
- 证据与边界见 `docs/evidence/media-controls-2026-12-19/`（三份探针 JSON + README）。硬件媒体键投递仍属真人验收项，本轮未推进。

## [1.3.0] - 2026-12-19

### 新增

- **画面方向：旋转与左右镜像**。画面比例弹层里新增「画面方向」分组——逆时针 90°、顺时针 90°、左右镜像、复位方向；快捷键 `Shift+R`（顺时针 90°，按四档归一）与 `Shift+M`（镜像开关）。竖屏素材和投到天花板/侧墙看的片子不用再开外部工具转画面。
  - 旋转只走 0/90/180/270 四档，连按不会停在 37° 这种中间角度；镜像与旋转互不覆盖（`vf` 链与 `video-rotate` 各自独立）。
  - **换片自动复位**：方向只是「这一部片的临时视角」，打开下一个文件回到原方向——不会出现下一部片莫名倒着播。
  - 不写配置文件、不跨会话记忆；复位方向恢复原状并清空镜像滤镜。
  - 弹层里这组点完不收弹层（转到对的方向常常要连点两三次），比例档位仍然是点一下就收起。
- **双字幕：第二字幕轨 + 独立高度**。字幕菜单下半段新增「第二字幕」——列出除主字幕以外的字幕轨，可为同一部片再挂一条（例如中文主字幕 + 英文对照），也可以「关闭第二字幕」；快捷键 `Shift+B` 轮换第二字幕、`Ctrl+Shift+V` 开关。设置 → 字幕新增「第二字幕位置」（默认 18%，即比主字幕的 8% 高一行）。
  - 两条字幕位置分别可调：主字幕「底部位置」管自己，第二字幕只受「第二字幕位置」影响，互不挤占。
  - **候选集排除主字幕正在用的那条**（同一条轨挂两次等于没开）；只有一条字幕轨的文件不显示这一段，`Shift+B` 给明确提示而不是静默无反应。
  - **换片复位**：第二字幕的轨号是「这一部片里的第几条」，打开下一个文件会回到关闭状态，避免旧轨号命中新片的另一条字幕。
- **音频直通（SPDIF / HDMI）**：设置 → 音频新增「音频直通（SPDIF / HDMI）」开关，默认关；打开后 AC3 / E-AC3 / DTS（含 DTS-HD、TrueHD）不再由本机解码，原码流直接交给功放或回音壁。
  - 音频页在「声道」与「音频延迟」之间多一行，hint 写明「耳机和普通音箱听不出区别，别为它们打开」「切换后从下一个文件开始算」——避免有人拿耳机试了以为没生效。
  - 关闭时向 mpv 写的是 `no` 而不是空串：空串在部分版本会被当成「不设例外、保持原样」，开关看着关了实际还在直通。
  - 持久化键 `audio.spdif`，重启后保持。
- **响度处理：音量归一化 + 夜间模式**。设置 → 音频新增「响度」段两个开关，默认都关。
  - **音量归一化**：把忽大忽小的响度拉到同一水平，连播和混装片源不用来回调音量；代价是极安静处的细节会被抬起一点。
  - **夜间模式**：压缩动态范围，突发巨响压低、对白相对抬起，夜里看片不吵人；音乐片和讲究原味动态的片源建议别开。
  - 两个开关共用同一条 mpv `af` 链（`lavfi` 桥接 `dynaudnorm` / `acompressor`），同开时固定「先归一化、再压缩」——顺序反了等于先削峰再拉平，夜间模式就白开了。
  - **换片不掉链**：`af` 是 mpv 的 per-file 选项，换文件会被清空；应用自己记住开关并在换片时重写一次，否则「开了归一化播到第二部片悄悄失效」。
  - 持久化键 `audio.normalize` / `audio.nightMode`，重启后保持。
- **系统媒体控制（Windows）**：Windows 上的媒体键、音量浮层与锁屏卡片现在都由 Palune 接管——按键盘或耳机上的播放/暂停、上一首、下一首，Palune 直接响应；音量浮层与锁屏上显示当前片名与进度，可以直接拖动定位。设置 → 通用 → 系统集成新增「系统媒体控制」，默认开。
  - 不走「抢占热键」那条路：Palune 只是加入系统媒体会话，所以别的播放器在播时媒体键归它、你在用 Palune 时才归 Palune，不会出现「装了 Palune，别的播放器媒体键全失灵」。
  - **关掉即交还**：开关一关，本进程立刻退出系统会话，媒体键与浮层回到上一个播放器，不需要重启。
  - 浮层副标题只在连播时显示「第几集 / 共几集」，单文件不写「1 / 1」这种废话。
  - 仅 Windows 提供；macOS / Linux 上这一行不显示（按不动的开关不如不显示）。
- **均衡器预设**：设置 → 音频新增「均衡器」段，一行「音色预设」，可选关闭 / 人声清晰 / 低音增强 / 影院 / 清亮，默认关。
  - 四档是固定曲线，不是滑杆：人声清晰压低 100Hz、300Hz 抬 3kHz、6kHz（对白听不清时用）；低音增强抬 60Hz、120Hz、略降 300Hz；影院低频与高频两端都抬；清亮收低频染色。
  - 走同一条 mpv `af` 链，顺序固定「均衡 → 归一化 → 压缩」——均衡若排在归一化之后，自动增益会跟着抬起来的频段继续压，等于自己抵消自己。
  - 界面上不做假滑杆：十段滑杆要先有「当前曲线可见 + 重置」，那是另一件事，说明文字里直接写明。
  - 持久化键 `audio.eq`，重启后保持。

### 修复

- **声道选择只认两档，选 2.1 / 7.1 会静默失效**：此前声道只把 `stereo` / `5.1` 认下来，其余一律回落 `auto`，而界面照样显示已选中——mpv 对错误布局是静默忽略的，界面上看不出来。现在白名单为 `auto / 单声道 / 立体声 / 2.1 / 5.1 / 7.1`，回读与界面同源。
- **面板收起后键盘回不到播放器**：媒体库面板收起时 Loader 只是不可见（`active` 仍为真），焦点留在看不见的面板里，快捷键全打在面板控件上。`closePanel()` 收尾补 `root.forceActiveFocus()`。由新增的 `--library-gate-probe` 当场抓到（此前既没人点过、门禁也照不出来）。

### 内部

- **抓图通道自己退出**：`--ui-capture` / `--ui-screen-capture` 拍完不再常驻（最后一张后再等 700ms 退出，退出码 0），需要拍完看窗口时设 `PALUNE_SHOT_KEEP=1`。此前只能由走查脚本按进程名杀，残留进程占着单实例锁与配置目录，下一轮会拍到旧窗口。
- **库开关可命令行派发**：`action("setLibraryEnabled", bool)` 进入 C++ 动作表；新增 `--library-gate-probe`，把 MAINPATH §2.5 第 4 条（面板开着时关库）从「只能真人点」变成可自动断言：面板打开 → 收起 → 开关落盘为关 → 焦点离开面板，并用「先把焦点按进面板」作正对照。本机 `verdict=PASS`。
- **`--p0-probe` 增加画面方向断言**：旋转四档归一（含 −270° 归一到 180°）、镜像 `vf=hflip`、复位清空、以及**帧级证据**（同一帧旋 90° 前后截图像素宽高互换 640×360 → 360×640）。顺带修了章节读取的竞态：`chapter-list` 在 `duration` 之后才到，同一份样本曾一次 3 章、一次 0 章，现在等章节非空再读。
- 走查脚本新增 M 链四个场景（`M1`–`M4`：三主题各一张比例+方向弹层、660×500 窄窗一张）。
- **`--p0-probe` 增加双字幕断言**：样本有 ≥2 条字幕轨时，挂第一条作主字幕、第二条作第二字幕，断言 `secondary-sid` 回读等于第二条轨号、`secondary-sub-pos` 回读 = 82（=100−18）、位置改 30 后回读 70、关闭后回读 `no` 且 QML 侧模型 id 归 −1，并落一张同帧带字幕截图；单字幕样本记「跳过」而不是假绿。
- 走查脚本新增 N 链七个场景（`N1`–`N3` 三主题双字幕菜单、`N4` 660×500 窄窗、`N5`/`N6` 设置字幕页 560 窄窗上下半、`N7` 1020 宽窗下半），并新建双字幕样本 `build/qa/p0-media/dual-sub.mkv` 与 `qa/runtime/samples/14-h264-1080p-dualsub.mkv`。
- 动作数 61 → 63（`cycleSecondarySubtitle` / `toggleSecondarySubtitle`），`tst_actions` 同步。
- **`--p0-probe` 增加音频直通断言**：`setAudioSpdif(true)` → 回读 `audio-spdif` 必须是 `ac3,eac3,dts,dts-hd,truehd`；再关 → 回读必须是 `no` 或空。判据写进 `checks.audioSpdif`，失败时把回读原文写进错误串。
- 走查脚本新增 O 链两个场景（`O1` 1020 宽窗音频页、`O2` 560 窄窗滚 260），覆盖「开关看得见 + 说明不挤出屏幕」。
- **`--p0-probe` 增加响度链断言**：四组合（只归一化 / 只夜间 / 都开 / 都关）各写一次 `af` 并回读，要求 mpv 解析后能读到对应滤波器名、都开时顺序为 `dynaudnorm` 在前，都关时回读为空串；再重开同一文件验证换片后链还在。判据进 `checks.audioFilters`。
- 走查脚本新增 P 链两个场景（`P1` 1020 宽窗滚 520、`P2` 560 窄窗滚 660），覆盖「响度段两行齐全、开关不被裁」。
- **`--p0-probe` 增加均衡器与声道断言**：均衡写 bass 读回三条 `equalizer`、再写 vocal+归一化断言 `equalizer` 全部排在 `dynaudnorm` 之前；声道写 `2.1` / `7.1` / `mono` 各读回同名布局，写白名单外布局断言回落 `auto`。判据进 `checks.audioFilters` / `checks.audioChannels`。
- 走查脚本新增 R 链三个场景（`R1` 1020 宽窗滚 700、`R2` 560 窄窗滚 660、`R3` 同上几何但预置 `audio.eq=vocal`），并给场景表加 `SeedSettings` 字段——抓图只有一帧，靠脚本点界面留不住「已选中」态，写本场景自己的 `settings.toml` 拍持久化值才是可复现证据。
- **新增 `--smtc-probe`**：把系统媒体控制从「只能人按键盘」变成可自动断言。先写元数据/状态/时间轴，再用 `GlobalSystemMediaTransportControlsSessionManager` **从系统侧读回**本进程会话（浮层上显示的就是这一份），断言标题、播放态、时长一致；然后模拟播放/暂停按钮与拖进度，断言 mpv 侧真的翻转、位置落到目标；最后关开关断言**系统侧会话消失**、重开断言回来。十五项 checks 全 `true`、`exit 0`。
- 走查脚本新增 Q 链两个场景（`Q1` 1020 宽窗滚 760、`Q2` 560 窄窗滚 1230），覆盖「系统集成段的系统媒体控制一行 + 说明 + 开关」。
- **SMTC 三个编译事实**（写在这里省下次翻 SDK）：播放态枚举是 `Windows::Media::MediaPlaybackStatus`（不是 `SystemMediaTransportControlsPlaybackStatus`，且没有 `Opened`）；`SystemMediaTransportControls` 没有 `PlayPause` 按钮，Shell 分开发 Play/Pause；该接口在 C++/WinRT 投影里是不带 uuid 的前向声明，`__uuidof` 编不过，须直接写 IID `99fa3ff4-1742-42a6-902e-087d41f965ec`（`windows.media.h` 的 `MIDL_INTERFACE`）。链接库 `WindowsApp.lib`，集合遍历要显式 include `winrt/Windows.Foundation.Collections.h`。

## [1.2.1] — 2026-12-19

1.2.0 之后的补丁版：两处用户可见的界面缺陷（慢启动提示缺失、媒体库面板叠字），外加宽屏非首屏取证补齐。不含播放内核改动，配置向后兼容。完整说明见 `docs/release-notes/1.2.1.md`。

### 修复

- **慢启动提示（文件名 + 不确定进度条）恢复**：1.2.0 的宽屏取证里这张图一直只有「PALUNE / 正在打开视频…」。查下来是两件事叠加：取证钩子的 `grabWindow()` 抓的是**上一次真正绘制的帧**（遮罩静止后不再重绘，抓到的仍是几百毫秒前那一帧），于是「1.5s 之后才出现的东西」永远拍不到；同时慢启动判定依赖一次性长定时器，在离屏/不重绘的窗口里会被压后。现在抓图前主动 `requestRepaint()` 并让事件循环跑 240ms，判定改用 `StartupClock` 进程时钟 200ms 轮询。K1 场景抓图延迟同步改 9s，确保落在判定之后。
- **媒体库面板改不透明**（`LibraryPanel.qml`）：卡片底从 `layerCard` 改为 `layerPopover`，抽屉态用 `layerSolid`，与队列浮窗同一口径。此前启动遮罩的「正在打开视频…」会从卡片下面透上来，和「媒体库还是空的」叠成两层字。

### 内部

- 抓图钩子新增 `PALUNE_SHOT_SEED_QUEUE`：按目录递归收集媒体文件后灌进 `PlayQueue`，用来拍队列长列表（此前空态没法造长列表）。配套 `tools/qa/make_queue_fixture.ps1` 生成「第一季 6 + 花絮 4」的夹具，走查脚本新增 D2「队列长列表分组」场景。
- 宽屏非首屏取证补齐：`docs/evidence/wide-states-2026-12-19/` 下 9 张 1440×900（A3 字幕菜单 / A4 媒体库面板 / D1 播放队列空态 / D2 队列长列表分组 / E1-E3 三主题同态 / K1 慢启动 / K2 远程缓冲百分比），1.2.0 发布说明里「宽屏非首屏未取证」这条已知限制随之关闭。
- **体积口径定案（DP-32）**：对外只认 Release 资产体积；本机 NSIS 包与 CI 包相差 6.8MB 属工具链差异，本机包只用于本地验装，不再追平。口径写进 `docs/runbook-1.0.0.md` §6。
- **门禁改成「退出码优先」**：自检报告是在收尾之前写出的，进程在析构阶段崩掉时报告照样是 PASS —— B 布局关窗崩溃（1.2.0 已修）就是这么漏过三个版本。现在 `verify_windows_install.ps1` 在退出码与报告之外，还断言配置目录里没有 `crashes/crash-*.json`；报告 PASS 而退出码非 0 时直接打 `::error::` 并按失败处理。
- 新增 `tools/release/verify_dual_theme.sh`：同一个二进制按 theme A / B 各起一次窗，退出码、报告 verdict/theme、崩溃记录三者都过才算通过。已接进 CI 矩阵（macOS / Linux）与 Release 的两个打包作业 —— macOS 跑装出来的 `.app`，Linux 跑要发出去的 AppImage（`APPIMAGE_EXTRACT_AND_RUN=1`，不需要 FUSE）。
- 单测 `theme` 的切换耗时判据改为取 3 次里的最好成绩（判据仍是 300ms）：共享 runner 上单次冷切换会被磁盘/杀软拖过线，2026-12-19 Windows 矩阵因此偶发红过一次。CI 单测失败时同时上传 `LastTest.log`，排障不再只有一行结论。
- 覆盖率作业给 `gcovr` 加 `--gcov-ignore-parse-errors negative_hits.warn_once_per_file`：gcov 自身缺陷（gcc#68080）会吐出 `branch N taken -2`，gcovr 默认据此整份退出，2026-12-19 让「单测覆盖率」作业在测试全绿的情况下变红。门槛仍是 75。
- 离线更新演练（`tools/qa/update_drill.py`）的用例改为**按客户端当前版本现场推**，并自己判定：脚本先用一份 `0.0.1` 清单问出 `currentVersion`，再生成同号 / 更旧 / 补丁 / 次版本 / 预发布 / 签名被篡改六档，任何一行与期望不符即 `exit 1`。此前版本号钉在 1.0.0 时代，客户端升到 1.2.0 后全部场景退化成「无更新」，「能发现新版本」这条正向路径等于没覆盖。

## [1.2.0] — 2026-12-19

1.1.1 之后的一版：界面做减法、更新通道换钥更稳、构建基线统一。不含播放内核改动，配置向后兼容。完整说明见 `docs/release-notes/1.2.0.md`。

### 布局 B：常驻层合并（U-01）

- B 皮肤的窗口常驻从「顶栏 52 + 控制条 82 = 134」收到「**36 + 52 = 88**」，回到 900 高窗口 90 的预算内（此前超 44，长期挂在设计偏离登记里）。900×900 下画面区多出 46px 高度。
- 顶栏只留品牌、面板入口（媒体库 / 队列）与窗控；「当前媒体 / 最近打开」两枚页签搬进右侧检查器头部，设置与全屏搬到控制条右端——与 A / C 同位置。
- 控制条高度两级统一取令牌（`controlBarB` 52 / `controlBarBCompact` 44），布局里不再写死高度：1.1.1 那笔「文档说 52、代码是 84」的账就是常量与令牌各存一份造成的。
- 窄窗空态卡改为按视频区居中并限宽：660 宽窗口下「选择一种打开方式」不再被右侧检查器截断、继续上次那行不再钻进栏里。

### 更新通道

- **更新签名支持多把公钥**：清单或安装包只要被当前内置的任意一把钥验过即通过。换钥改为「先发双钥版 → 再用新钥签 → 最后删旧钥」，不再需要一次切换窗口内赌单钥。

### 修复

- **布局 B 关窗崩溃**：B 皮肤在窗口销毁途中仍会回调 `setVideoInsets()`，对齐几何时踩到半销毁的覆盖窗，进程以 SIGABRT 退出（退出码 3，每次关窗都写一份崩溃记录）。现在 `WindowController` 一进析构就置位 `m_tearingDown`，来自 QML 的几何回调一律丢弃。验装脚本也补了「A + B 双主题各起一次窗」，此前只用干净配置起窗、实际回退到 A，B 的收尾缺陷从未被门禁覆盖。

### 内部

- 构建基线统一到 **Qt 6.9.3**（本机最小 SDK 含 `qtsvg`），门禁与 `qmllint` 以 6.9.3 为准；`MediaLibraryService` 行覆盖率从 65% 提到 **80%**，CI 覆盖率门槛 70 → 75。
- 清理 `_scratch` 等临时产物约 1.2 GB。

## [1.1.1] — 2026-12-18

1.1.0 之后的一整批体验改造与缺陷修复，不含内核改动，配置向后兼容。完整说明见 `docs/release-notes/1.1.1.md`。

### 找片与字幕

- 控制条加**画面比例**档位菜单（自动 / 填充 / 16:9 / 4:3 / 21:9 / 1:1）。
- **拖入文件夹递归展开**、**粘贴路径或网络地址**直接播，空态与媒体库面板都有入口。
- **在线字幕搜索**（本地目录 + OpenSubtitles），选中即下载落盘并挂载；Key 可在设置 → 字幕里填。
- **记住选过的字幕**，下次打开自动挂回。
- **ASS 样式三档**：跟随文件 / 统一我的样式 / 只要文字。

### 媒体库与续播

- 剧集「**继续第 N 集**」，看完一集直接接下一集。
- **本地观看历史**（`configDir/watch-history.json`）：媒体库关着也记录看到哪儿、看完没有，设置里可清空。
- B 布局检查器高度按内容自适应、窄窗按宽度夹取。

### 界面

- 控制条与设置改成 SVG 图标按钮 + 悬停提示，进度条有最小宽度，窄窗按容量账本收按钮。
- 三布局控制条收敛到同一套容量账本（`TransportCapacity`）。
- 窗口几何收敛到可用区，去掉边框 1px 亮线；设置浮层让位标题栏与控制条。
- B 皮肤：技术条无数据整条隐藏、检查器不再卡片套卡片、文件名不再印两遍。

### 更新通道

- 加速镜像 1 → 6 条，并修掉「界面选中代理通道、实际仍直连 github.com」的缺陷（选择与下载现在由 `downloadUrl()` 与单测钉在一起）。
- 下载通道改下拉：收起态一行（通道名 · 实测耗时），网址只在选中项下方显示；测速取 2 MiB 分段下载实测值。

### 修复

- 三布局动作位置不一致收敛到 `qml/shell/action_map.json`，CI 逐主题核对。
- 章节图标改书签造型，与字幕图标拉开区分。
- 剧集钻取取顺序时补类型转换，修 `qmllint` 报 `missing-property`（CI 静态门禁因此红过）。
- `update` / `subtitlememory` / `seriesresume` 三个单测改用 `QTEST_GUILESS_MAIN`：不再依赖 Qt 平台插件，无显示的 Linux CI 也能起。

## [1.1.0] — 2026-12-17

播放队列从「点一下把画面盖住的弹窗」改成右侧浮窗，并补齐分组、常驻与目录监控；界面上的文字按钮换成一整套 SVG 图标。不含播放内核改动。

### 播放队列

- **右侧浮窗**：队列浮在画面上方，不再挤压或遮挡正在播放的画面（1.0.0 的整窗覆盖卡、以及中途试过又否掉的「停靠挤压侧栏」都已删除）。浮窗距顶部标题胶囊与底部控制条都留白，三套布局一致。
- **固定常驻**：面板右上角图钉可把队列钉住常驻；未固定时点面板外任意位置即收起，Esc 同样收起。
- **按文件夹分组**：列表按来源目录分组，组头显示文件夹图标、目录名与该组条数；网络串流归到主机名一组。窄窗口下 5 条以内完整显示，超出出现可见滚动条。
- **监控播放文件夹**：设置 → 播放 → 播放队列，可开启「监控播放文件夹」，添加任意多个目录。开启后每分钟对齐一次：目录里新增的媒体文件自动入队，已删除的文件自动出队。默认关闭。

### 界面

- 队列、设置与各处动作按钮统一换成 SVG 图标按钮：矢量源 + 按设备像素比取源尺寸，高分屏不糊；图标尺寸走既有令牌阶梯，命中区固定 32×32，奇数尺寸不再落到半像素。图标按钮均带无障碍名与悬停提示。

### 修复

- **Windows 本地路径被当成网址**：从资源管理器拖文件进队列、目录监控入队、右键「加入队列」三条路径都可能把 `D:\我的 视频\a.mp4` 存成 `d:%5C我的%20视频%5Ca.mp4`，条目看得见但播不了。现在本地路径按 Windows 语义归一化，载入时还会把历史版本存下的坏条目还原。
- **目录监控日志与实际不符**：监控写「新增 5 项」时实际只入队 1 条，且每 60 秒重复判缺。现在计数取自真实的队列长度变化，判缺两侧同一口径。
- 设置页「滚到某处再截图」的走查钩子此前静默失效（根项缺 `contentScrollY`），已修，并新增切页后再滚的探针环境变量。
- 新增 `tools/ci/check_qml_imports.py`：QML 用了 Controls 控件却没 import 会直接拦下。

## [1.0.0] — 2026-12-17

首个正式版。范围与 RC 期一致：**只做缺陷修复与残缺补齐，不含新功能、不改结构**；媒体库可整体关闭，关掉后仍是完整的本地播放器。

### 播放

- libmpv 播放内核，硬解 / 缓存 / 音频 / 字幕样式与音量在初始化前后各下发一次，避免设置静默失效；`osd-level=0`，所有提示走界面 toast。
- 字幕：字号 / 描边 / 底部位置在菜单内就地可调并同帧生效；音轨与字幕轨切换、外挂字幕记忆、字幕自动选择、章节列表与跳转。
- 首帧与缓冲、逐帧步进、播放进度与音量条的几何对齐（滑块可视位置与凝视/点击落点一致）。

### 媒体库（可关闭）

- 本地扫描 / 索引 / 缩略图 / 海报墙 + 列表；海报墙瓦片固定 2:3，封面三态（真图淡入 / 骨架 / 缺图首字）不跳版。
- 扫描过程可见可中止：发现阶段给不确定态与「已发现 N 项」，缩略图阶段给确定态进度，随时可取消且保留已建索引；取消后重扫能正常完成。
- 媒体服务器：Jellyfin / Emby 已可用，Plex 走 PIN 登录（仅直连播放）；多服务器并行聚合、逐台状态与「重试这台」、在线态 5 分钟安静体检并写明「最后检查 HH:mm」。
- **媒体库可在设置里整体关闭**（无二次确认，改 toast 提示），关闭后不出站、不扫描，界面回到纯本地播放形态。

### 界面与工程

- 三套布局 A（经典）/ B（工作台）/ C（沉浸）与四层主题架构；自绘无边框主窗 + 独立顶层设置窗。
- 设置 8 页（通用 / 播放 / 字幕 / 音频 / 快捷键 / 媒体库 / 存储 / 关于），窄窗与 560 宽下页签不叠字、卡片不溢出。
- 更新机制：清单签名 + 产物签名 + 镜像回退 + 断点续传（测试密钥形态）。
- 门禁：分层、品牌词、硬编码文案、i18n、设计令牌、动作对齐六项静态检查 + 版本号校验 + QML 运行时检查，随 CI 与本地发版流程一起跑。

### 已知限制

- 生产签名按产品决策未做，首次运行可能触发 SmartScreen。
- macOS / Linux 只经 CI 构建与单测，无真机视觉验证；Windows 为唯一实机验证平台。
- 无 NAS 实机条件：媒体服务器连通性、超大目录扫描体验、`docs/manual-acceptance.md` 的 11 项人工验收仍待有条件的人实地勾选。
- 媒体库门控的进程级取证（关库后无出站连接、重启后配置仍在、面板打开时关库）与「关库后完整放完一部片」留待实机操作取证，代码与界面层已覆盖。

各 RC 的逐条变更见下方 `[1.0.0-RC12]` 起的各段；完整发版说明见 `docs/release-notes/1.0.0.md`。

## [1.0.0-RC12] — 2026-12-17

### 修复

- **海报墙几何固定为 2:3（B2）**：格子高度不再由「格宽 × 1.5 + 50」反推，改为显式三段——封面 `tileWidth × 3/2` 由格宽算死、文字带（`spaceM + lineBody + spaceXS + lineCaption + spaceXS`）为常量，`cellHeight = tileHeight + 2×spaceXS + 文字带`。任何窗口宽度下封面形状一致，文字不再挤压封面。
- **海报三态占位（B2）**：真图（`Image.Ready` 后 150 ms 淡入）、骨架（同形状渐变色块 + 900 ms 呼吸条）、缺图占位（类型首字）互斥且同尺寸，封面加载不再导致版面跳动。
- **扫描进度可见、可中止（B5）**：`MediaLibraryService` 暴露 `scanFound / scanTotal / scanDone`；发现阶段给不确定态光条与「已发现 N 项，正在整理…」，缩略图阶段切确定态进度条与「缩略图 a / b」，并给「取消扫描」按钮。取消后已建索引保留。
- **取消后可重扫（B5）**：`scanInBackground()` 开头复位 abort 标志——此前取消一次后重扫会立刻空转。单测 `scanCancelStopsAndRescanStillWorks` 覆盖「取消即停 + 重扫仍能完成 + 计数落满」，并做过删掉复位行的反证（当场变红）。

### 说明

- 本版为 1.0.0 体验收口候选，不含新功能、不改结构；媒体库仍可整体关闭且关闭后不影响本地播放。
## [1.0.0-RC11] — 2026-12-17

媒体库这边只动一件事：**「连不上」不再是一句总状态，而是每台自己的事**。仍然不加功能、不改结构。

- **每台服务器有自己的状态与重试**：卡片上分行写「在线 / 正在检查… / 连接失败 / 未连接」，失败的那台单独给「重试这台」——之前那个「重试连接」其实是把所有服务器一起重拉，已经连着的两台也跟着抖一次。
- **在线态会自己更新**：每 5 分钟做一次安静体检（只看应用在前台、媒体库开着、且没有刷新在跑的时候），不再需要用户手动点一次才知道服务器掉没掉。体检不弹任何提示，只在卡片上更新状态。
- **状态有出处**：每台卡片写明「最后检查 08:59」，用户不用对着一个不知道多旧的「在线」猜。

## [1.0.0-RC10] — 2026-12-17

仍不加功能：本版只清「关掉媒体库之后」和「空态」两处的体验毛刺，外加一条走查自身的缺陷（证据会串场景）。

- **空态不再只有「能做什么」**：没有播放记录时补一句「还没有播放记录：打开一个视频后，这里会记住你上次看到哪。」，有记录时这句让位给「继续上次」那一行，不和它抢位置。
- **关掉媒体库会当场说清楚**：拨到关闭后提示「已切回纯本地播放器，服务器配置与凭据都保留，随时可以再打开」，不再没有任何反馈；也没有加二次确认弹窗——关闭不是破坏性操作。
- **mpv 自己的提示条关掉了**：`osd-level=0`。之前拖动进度、调音量、改倍速时，画面里会闪一层 mpv 自绘的英文数字，和界面自己的 toast 重复且风格突兀。
- **走查工具修掉一处证据串场**：同一次走查里各场景原本共用一个配置目录，前一个场景种下的「继续上次」会漏到后一个本该空着的场景里（新加的空态窄窗场景因此拍到的是别人的记录）。改为每个场景独立的配置目录，日志按写入时间合并后再判冷启动分组。

## [1.0.0-RC9] — 2026-12-16

不新增功能、不改结构。主链路 A 的三件事：字幕样式就地可调且**真的生效**、章节按钮两态都有话说；外加一个比这两件都重要的修复——启动那一刻，所有播放器设置其实从未下发到 mpv。

- **空态第一屏能回答「我接下来能做什么」**：打开文件 / 打开文件夹 / 拖入提示三个入口，加上「继续上次 · 文件名 · 看到 mm:ss」一行；关掉媒体库也照样有续播入口。
- **「打开文件夹」会说明白**：整夹入队并播第一个，同时提示「已加入 N 项，正在播放第一个」。
- **媒体库可以关掉了**：设置 → 通用新增「媒体库（可选）」，关掉后不再扫描本地目录、不再连接服务器，右键菜单 / 三套布局 / 空态卡 / 设置页签里的入口一起消失，已保存的服务器与凭据保留，随时可以再打开。全新安装默认关闭，已经配过目录或服务器的用户保持开启。
- **「打开最近」搬出媒体库**：右键菜单新增「打开最近」子菜单（最近 10 条，带文件名），关掉媒体库后本地用户仍有「上次看到哪儿」的入口。
- **存储页同步**：媒体库关闭时「重建媒体库索引」按钮隐藏，不再留一个点了也白点的按钮。
- **逐帧、A-B 循环接上**：逐帧改成 mpv 原生 `frame-step`（`.` 下一帧、`,` 上一帧），原来占着这两个键的 ±1 秒跳转挪到 `Shift+.` / `Shift+,`；A-B 循环 `[` 三段式走完「设起点 → 设终点 → 取消」，`]` 直接取消，进度条上画出循环区间与两个端点，控制条出现「A-B 循环中」。
- **截图更像播放器**：文件名从截图时刻改成片内时间码（`影片名-00h12m34s.png`），toast 只报文件名，右键菜单与设置 → 关于页新增「打开截图目录」（`Ctrl+Shift+S`）；截图目录留空时回落到家目录，与落盘口径一致。
- **启动不再黑着等**：首帧前给确定态（`PALUNE` 字标 + 「正在准备…」/「正在打开视频…」，启动够快时自动不出现）；顺带修掉设置窗 QML 预热阻塞主线程 1.4–2.2 s 的启动卡顿——预热改为「用户空闲 1.2 s 后才做」，不再压在第一下点击上，冷启动到可交互从 3.3 s 降到 0.9–1.3 s。
- **「启动时显示媒体库」**：设置 → 通用 → 启动与关闭新增开关，开了就开机直接进海报墙；媒体库关闭时开关置灰并说明去哪儿打开。
- **续播不再悄悄跳位置**：从上次位置继续时给一条「已从 mm:ss 继续 · 从头播放」提示，10 秒自动收起；右键菜单同步新增「从头播放」。
- **打开文件快了一大截**：有文件冷启动从 2.6–2.9 s 降到 **0.74–0.84 s**（480p、200% DPI，3 轮）。病根不是解码，是界面线程上一堆同步读 mpv 属性的调用：mpv 建视频输出时独占核心锁，一次读就能卡 388 ms、一段轮询 1.7 s。改成「属性变更由 mpv 主动推 + 需要时异步取」，写属性也改异步；建视频输出那 2.5 s 内的轨表/视频信息刷新合并到首帧后一次性补发。
- **等得久也不再是黑屏干等**：首帧超过 1.5 s 时，启动遮罩会报出正在打开的文件名并跑一条不确定进度；远程地址或大文件卡住时，底部给「正在缓冲 N%」，控制条照常可点。
- **字幕不会自己又打开**：修掉「刚按 V 关掉字幕，马上又被自动打开」的时序问题（排队中的选轨写入晚到，关字幕后有 2.5 s 守护窗口补写一次 no）。
- **字幕样式就地可调**：字幕菜单里直接有字号 / 描边 / 底部位置三个步进器，改完当前帧立刻变，不用回设置页、不用重开文件。
- **章节按钮不再时隐时现**：没有章节的片子也保留章节按钮（显示「章节 0」，稍微压暗），点开写明「当前文件没有章节」；有章节时按钮上是章数，菜单里能直接跳。
- **设置里的播放选项现在真的生效了**：修掉一个启动时机的老问题——硬解、缓存、音频通道、字幕样式、音量、倍速这些选项在启动那一刻落在 mpv 还没建好的时候，等于没下发（表现为「设置改了没反应，重启也一样」）。现在 mpv 就绪后会补一次，日志也会在写入被丢弃时留痕。
- **界面自检剩余项**：媒体服务器周期性探测（UI-08）、A 主题空态缺“为什么是空的”的解释（UI-11）、mpv 未显式 `osd-level=0` 仍可能在 seek/音量时闪一次自绘 OSD（UI-14）。均不影响主要链路，排在 1.0.0 之后的补丁版。

## [1.0.0-RC8] — 2026-12-16

不新增功能。RC7 的设置页取证图宽度是错的（`PALUNE_SHOT_SETTINGS_WIDTH` 在 `reposition()` 被 `setGeometry` 覆盖，实际拍的是 1020 宽），按真实 560 宽重拍后暴露两处，连同一处文案一起收掉。

- **窄窗页签不再压内容**：560 宽下 8 个页签排不进一行，`Flow` 高度写死 26 把换行的第二行裁掉、压到内容首标题上。页签宽改为按可用宽均分（`max(52, min(64, 可用宽/8))`），高度改用内容自身高度，560 宽下 8 个一行排满。
- **走查宽度注入修好**：`reposition()` 现在同样读 `PALUNE_SHOT_SETTINGS_WIDTH`；抓图按像素尺寸回读核对（1120×940 = 560×470 @200%），不再出现「拍的是 1020 却当 560 用」。
- **关于页版本行**：`Qt 1.0.0-RC7` → `Qt 6.8.3`，新增 `WindowController::qtVersion()` 走 `qVersion()`，不再拿应用版本冒充 Qt 版本。
- **走查覆盖断言**：场景表 `F 设置排版` 扩到 17 个（8 页 × 标准/560 窄窗 + 3 条滚后切页），并加静态覆盖断言（每页有场景、每页有窄窗、可滚页有滚后切页，缺一项抛错）。

## [1.0.0-RC7] — 2026-12-16

不新增功能、不改结构。回应实机反馈：小屏把设置窗压窄后，「设置 → 通用」首标题被裁、主题卡片钻到滚动条下面、默认程序列铺出原始 ProgID。

- **设置页窄窗排版**：换页不再保留上一页的滚动位置（长页滚到底切到短页时，新页首个标题会贴在裁切边上）；独立设置窗在小屏被压窄时同样走窄窗排版（顶部横向页签、收紧边距），主题卡片按可用宽度 `min(108, 宽/3)` 均分，不再溢出到滚动条下面；默认程序列把 `AppX…` 这类原始 ProgID 换成可读名（`系统默认应用` / `mpc-be64`），原始值移入 tooltip。证据 `docs/evidence/ui-narrow-2026-12-16/`。
- **走查补齐设置排版链**：`run_experience_audit.ps1` 新增 `F 设置排版` 6 个场景（标准窗 / 560 窄窗 × 三主题 / 滚后切页），并新增 `tools/qa/capture_settings_narrow.ps1` 单跑；设置窗支持 `PALUNE_SHOT_SETTINGS_WIDTH` 与 `PALUNE_SHOT_SETTINGS_SCROLL`，可在本机复现小屏条件。

## [1.0.0-RC6] — 2026-12-16

不新增功能。按 `docs/evidence/ui-audit-2026-12-16/report.md` 的界面自检结论做修复，14 项里已修 10 项、按结构改造转入 1.1 的 1 项、留作后续补丁 3 项。

- **命中区抬到桌面下限 32**：`minHit` 26→32、`ctrlH` 26→32、`ctrlHL` 30→32、`hitPad` 4→6（22 高的小徽标与 20 高的开关靠 `hitPad` 补到 34/32）。三皮肤 12 场景重跑，控制条与胶囊无挤压。
- **设置页不再默认摆配置键**：40 处说明行拆成“决策层常驻 + 配置键收进「参数」触发器”；`[update] proxy`、`playback.targetPeakNits` 两处漏网的键名一并收掉，界面上不再出现 `ini` 段名与驼峰键。
- **重复与歧义文案**：服务器失败卡去掉行内重复的「连接失败」，只留原因；队列里两个同名「清空」改成「清空队列」/「清空最近」；「添加服务器」改「新建服务器」且仅在有服务器时出现；媒体库页解释压成一行，索引文件行在不可用时不再占位。
- **二级菜单贴触发侧**：音轨/字幕/章节菜单从窗口水平居中改为贴右下角，与「字幕」按钮中心的水平距离由 409 px 收到 59 px，窄窗夹边不顶出屏幕。
- **窗口控制三键在亮画面可辨认**：底板从 8% 白高光改为深色浮层底板（新增 `floatPlate` / `floatPlateHover` 令牌），叠在白底上图标对比度 1.20:1 → 3.94:1，达到 WCAG 1.4.11 非文本 3:1。
- **规范补章**：`docs/DESIGN-SYSTEM.md` 新增 §13 层级与常驻清单（三层定义 + 三皮肤 × 元素清单 + 逐皮肤预算核算）、§11.1a 偏离登记（`U-01` B 双层超预算、`U-02` 媒体库 P0/P1 跳变、`U-03` 队列在 B 为常驻页签、`U-04` 导航行超 32），§7.1 补浮层底板取值与对比度下限。
- **英文翻译不再是半成品**：`tools/qa/gen_i18n.py` 补齐 23 条历史缺口 + 3 条新串，`i18n/palune_en_US.ts` 579 条、`lrelease` 0 未完成。
- **更新检查认全版本号**：客户端不再只认 `1.0.0`。`1.0.1`、`1.1.0` 这类正式补丁/次版本号，以及 `-betaN`、`-RCn` 后缀的清单都能正常解析；清单版本比当前更旧时（如 `0.9.9`）正确判为“已是最新”，不再报格式错误。签名校验不变，篡改清单仍然拒绝。
- **媒体库路径归一化**：粘贴或拖入带尾分隔符、正斜杠的路径时，同一个目录不会再被记成两条。
- **预发布期也能收到更新**：清单来源新增「预发布通道」（固定指针 release `update-rc` 的 `latest.json`），排在官方源之后、加速镜像之前；单个来源 404 不再直接判「无清单」，而是继续试下一条，全部 404 才报该通道暂无清单。RC 版清单的 `channel` 必须写 `stable`（客户端只把带 `-alpha` 的版本当预发布），写错会让整份清单被判为通道不一致。实测：官方源 404 → 预发布通道 200 且签名通过 → 同版本判 `uptodate`；喂一份 `1.0.0-RC7` 清单则正确报 `available`。
- **质量门禁**：静态门禁 6 项全 0，`ctest` 15/15；界面证据见 `docs/evidence/ui-fix-2026-12-16/`、`ui-hitarea-2026-12-16/`、`ui-09-2026-12-16/`、`ui-12-2026-12-16/`。

## [1.0.0-RC5] — 2026-12-15

不新增功能，只修首轮体验走查（`docs/evidence/experience-audit/2026-12-15/`）里挡住新用户的问题。

- **面板与控制条**：媒体库/队列/设置打开时，底部控制条与窗口按钮不再被面板压住；B 主题面板打开时收起检查器与技术条；C 主题抽屉的关闭键避开窗口按钮。
- **控制条容量**：按控制条自身可用宽度取舍按钮，媒体库侧栏打开时先收轨道菜单再收媒体库/队列，"设置/全屏"始终保留；只有媒体库侧栏让位，设置/队列不再缩排。
- **媒体库**：支持把文件夹拖进面板加入媒体库（新增 `MediaLibraryService::addRootPath`）；空态只剩一个主按钮并提示可拖入；没有任何可筛内容时不再摆出筛选/搜索/排序/视图切换。
- **媒体服务器**：发现服务器行内按钮改名"连接这台"，与表单"保存并连接"区分；失败卡片加"重试连接"；"仅远程，需 Plex Pass"补原因与出路；别名输入只出现在当前卡片。
- **设置**：账户区块不再出现版本路线图式文案；Plex 令牌字段去掉协议字段名，引导改用 Plex 登录；第三栏（字幕预览 + BT.2390）只在播放/字幕页出现。
- **三主题动作一致**：新增 `qml/shell/action_map.json` 作为"动作 → 位置"的唯一来源，配 `tools/ci/check_action_parity.py` 门禁（CI 与发版流程都会跑），任主题缺一个入口或多出一个未登记动作即判红。补齐 B/C 的"静音"，B 的队列页签登记为 `openQueue`，B 顶栏顺序改为"媒体库 → 队列"与 A/C 一致。
- **切换布局**：从 B 专属按钮改为三主题共用入口（右键菜单 + 设置 → 通用 → 主题卡片）。
- **轨道命名**：音轨/字幕行不再显示"轨道 1 subrip"这类内部口径，改为"标题 → 外挂字幕文件名 → 语言名 → 编码"；都没有时写明"内嵌字幕 · 第 N 条"，强制字幕单独标"强制"。
- **B 主题顶栏与技术条**：文件名独立居中、过长省略中断、紧凑档不显示；技术条按窗口宽度分档，窄窗只留解码/硬解，宽窗才补帧率、码率、HDR、音轨数、字幕数，不再出现被截掉一半的字段。
- **播放队列**：头部按钮按"入队 / 存盘 / 危险"分组；条目副行只显示所在目录，不再铺整条绝对路径；窗口不高时卡片自动落在顶栏与控制条之间，标题行和"最近打开"不再被压住；卡片改为不透明底，视频亮部不会从面板下面透上来。
- **最近打开**：只收音视频文件，抓图/字幕/文档不再混进列表。
- **媒体库添加目录**：除系统对话框与拖拽外新增「粘贴路径」——粘一条 `D:\Movies` 或 `\\NAS\Media` 回车即加入，路径不存在或重复就地提示，不再要求一层层点进对话框。
- **媒体服务器卡片**：名称旁用文字写明「在线 / 连接失败 / 未连接」（此前只有一个颜色圆点）；失败详情默认收成一行摘要，需要时点「详情」展开整段报错，重试按钮不再被长报错挤出视野。
- **走查隔离**：`run_experience_audit.ps1` 默认跑在独立 profile（`qa/cfg-audit`，可用 `-ConfigDir` / `-KeepConfig` 调整），抓图不再改本机真实设置、主题与最近记录。
- **工具**：`tools/qa/run_experience_audit.ps1` 把 `-OutDir` 规范成绝对路径并自动建目录；新增 `--ui-size`（默认 1440x900）固定抓图窗口尺寸，`Palune.exe` 同步支持 `--ui-size WxH`，并在抓图前强制显示控件（否则播放中控制条 2.5s 自动隐藏，证据图里根本没有控制条）；`--ui-size` 会先放开窗口尺寸上限，避免被屏幕尺寸钳死。

## [1.0.0-RC4] — 2026-12-03

安装包：Windows NSIS + MSI、macOS arm64 dmg、Linux AppImage + deb + rpm（6 个），随附签名清单 `latest.json`、`SHA256SUMS`、`build-record.json` 与安装自检证据。

- **媒体服务器**
  - 新增 Plex PIN 登录：创建 PIN → 授权页 → 轮询 → 服务器列表 → 保存；Plex 作为主服务器时播放方式置灰。
  - 多服务器并行聚合；令牌按服务器隔离，跨服条目与剧集键唯一化；支持别名、媒体库筛选、删除回退。
  - 剧集 / 季 / 集聚合、库选择、多配置与转码续播。
- **媒体库**：来源页签、最近条目（续播 / 移除）、类型筛选、剧集进度、Series 主图、表头排序；非 Windows 平台改用 ffmpeg 生成缩略图。
- **播放**：章节归属统一（0.5s 容差）、章节刻度可点、`Ctrl+Shift+C` 章节菜单、上下章切换、倍速预设、关于页显示真实 mpv 版本。
- **队列与桌面**：队列行来源信息、清空确认、最近区自适应；托盘菜单（播放 / 暂停 / 上一首 / 下一首 / 最近 / 设置）；窗口圆角收敛为单一形状来源；退出语义统一。
- **更新**：支持取消下载、手动代理、收紧错误态按钮；修清单 404 与 token 脱敏。
- **自动化**：`--ui-actions name:value`；设置页截图支持服务器 / Plex 桩数据与自定义窗口高度。
- **工程**：main CI 全绿，单测覆盖率 77%（门槛 70%），`MediaLibraryService` 由 28% 提升到 66%；本机 `ctest` 15/15；六个安装包三方哈希（`SHA256SUMS` / 清单 `payload.sha256` / GitHub digest）逐条一致。

已知限制：仍使用 `palune-test` 测试签名密钥；Plex 真机全链路未验证；macOS / Linux 仅 CI 通过，未做真机视觉验证。

## [1.0.0-RC3] — 2026-12-01

- **桌面集成**：单实例、文件关联（`palune://`）、播放队列、贴合视频比例、字幕自动选择。
- **安装器**：静默安装不再被自检弹框挂死（CPack 引号转义导致 `ExecWait` 非法）；卸载不再残留 `bin` 目录；启动命令与文件关联命令修正。
- **CI / 打包**：`qmllint` 输出目录不存在时先创建；修 macOS 单测 `libsodium.dylib` 搜索路径。
- **首次提供六平台安装包**（此前仅 Windows exe）。

流程记录：本轮 tag 共重指三次（`1ba49d1` → `4653327` → `05e042e`），前两次 CI 未触达 publish，未产生零散资产。

## [1.0.0-RC2] — 2026-11-15

- 圆角白边收敛到系统绘制；图标改为平台合规形态；覆盖窗分层修正；新增出包依赖门禁。
- 修 CI 红灯：分层违规改走 `win.action`、`tst_playqueue` 改 `QTEST_GUILESS_MAIN`、排序去掉 locale 依赖、补齐 40 条英文翻译、修 macOS 组合键查表顺序与字幕预览字体回退。
- RC2 安装包基于 `e1eca14` 构建；后续 CI 修复未重新打包。

## [1.0.0-RC1] — 2026-11-08（2026-11-14 由 `1.0.0-RC` 改名并重新打包）

首个候选版，M1–M4 主线收口。

- **播放与窗口**：无边框主窗 + 独立设置窗（单一任务栏 / Alt-Tab 入口）；libmpv 运行时加载，`vo=gpu-next` + `gpu-context=d3d11` + `hwdec=d3d11va`。
- **主题**：四层架构（tokens → components → layouts A/B/C → ThemeRegistry）；切换 `<300ms` 不断播、无黑帧；非法配置回退 A。
- **本地媒体库**：递归扫描、索引持久化与损坏重建、系统缩略图、海报墙 / 列表、失效根目录清理。
- **媒体服务器**：Jellyfin / Emby 可用（连接表单、测试连接、保存 / 删除、重启回填、拉库与进度上报）；token 与密码改走系统凭据存储，旧明文自动迁移并删除。
- **更新链路**：清单多源回退（直连 → 内置加速镜像 → 自定义镜像），匿名可读，客户端不内嵌凭据。
- **安装器**：每个运行目录自带 `platforms`，结束自检；提示改为单行（NSIS 字符串跨行会被判未闭合）；Qt 平台插件缺失不再弹英文框。
- **UI 收口**：六条 RC UI 缺陷修复，设置 P0 五组取证。

注意：改名后旧 `1.0.0-RC` 的 tag 与下载链接均为 404，已装用户重装 RC1 即可。

## 开发期（alpha）

仅 `alpha1`、`alpha4`、`alpha5` 有远端 Release；`alpha7`、`alpha8`、`alpha9`、`alpha10` 只有本地 / 远端 tag，未单独发布，能力并入 RC1。

| tag | 日期 | 要点 |
| --- | --- | --- |
| `1.0.0-alpha1` | 2026-11-06 | M0 落地：双窗播放骨架（`VideoWindow` + `OverlayWindow`）、版本号校验、设置页更新模块、三平台 CI 与发布工作流 |
| `1.0.0-alpha4` | 2026-11-07 | 安装器三处致命问题：装完无法运行（缺 CRT 与 QML 模块）、无开始菜单 / 桌面快捷方式、许可协议乱码（改 RTF） |
| `1.0.0-alpha5` | 2026-11-07 | 修 alpha4 不可用问题；新增折角图标与实机逐屏对照 |
| `1.0.0-alpha7` | 2026-11-07 | UI 结构对齐设计稿：媒体库三形态、布局 B 检查器让位、设置三栏 / 弹出卡、空态规则（未发布） |
| `1.0.0-alpha8` | 2026-11-08 | 消除实机三处方框与设置窗裁剪（NC 绘制 + 独立设置窗，未发布） |
| `1.0.0-alpha9` | 2026-11-08 | 以 `wave-clay-dark.svg` 为唯一源重建全平台图标（未发布） |
| `1.0.0-alpha10` | 2026-11-08 | 修六处实机缺陷；补主题 / 全屏 / 最大化 / DPR 矩阵证据（未发布） |

`1.0.0` 这个 tag 在本地旧提交上保留但从未推送，等正式收口后按正式通道单独处理，不代表任何已发布的正式版。
- **4.9.0-beta44**：T-134 定位默认改关键帧即时续播，拖动期间只临时静音不暂停；4K HEVC 长 GOP 探针全组 PASS。
- **4.9.0-beta45**：T-135 缩略图后台改 D3D11 硬件解码与缩放取帧，打开文件后预载并预热渲染管线，防抖降到 35ms 并沿移动方向预热后续 3 格；4K HEVC 样片冷取 146ms、相邻格缓存命中 0ms，软件回退 240ms。
- **4.9.0-beta46**：T-136 缩略图改关键帧预览 + 精确帧替换两段出图，去掉 35ms 防抖，换格保留上一张已解码图至新图完成；新请求 20ms 内打断旧格且旧格不落盘不发信号；4K HEVC 样片首帧 46–51ms、精确帧 199–203ms、缓存命中 0ms，`tst_seekthumb` 4 项通过。
- **4.9.0 正式版（2027-01-02）**：把 4.9.0-beta1 至 beta46 收口为正式版；播放定位默认关键帧即时续播（可选择精确档）、拖动画面跟手且松手不回跳、进度条悬停缩略图走 D3D11 硬件取帧与关键帧预览 + 精确帧替换；Windows 播放输出迁到 D3D11 单窗零拷贝，启动与内存做性能治理，B 布局退场只留经典与沉浸两套。
