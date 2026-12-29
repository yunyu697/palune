# Palune 待办（唯一清单）

**待办 93 · 进行中 0 · 待验收 4 · 已完成 74 · 挂账 14 · 待开工 1**

主线（2026-12-26 四次校准）：产品目标是「原生感标杆的上手体验 + 高控制粒度播放器的可控性 + 媒体库连接，整体体验超过两者」，**不是**复刻 mpv 配置生态。执行顺序改为**先有全局设计，再谈功能**：

1. **4.4.0 设计基线批**（本批，不产出新功能）：`docs/PRODUCT.md`（L0 做什么）+ `docs/STRUCTURE-CATALOG.md`（L1 一件东西一个家）+ 单一几何真值 T-38 + 形状适配层 T-39 + 复用门禁 T-41/T-42 + 壳层搬迁 T-43 + 文档职责边界 T-44。
2. **4.4.1 起功能线**：能力表与状态中心（T-32）→ 手速层（T-29/T-30/T-33）→ 控制粒度（T-34）→ 原生感（T-35）→ 媒体库闭环（T-36/T-37）。
3. T-11～T-20 属审美级决策，排在功能线之后。

规则：条目只增不删；每条带 ID、出口判据、状态（待开工 / 进行中 / 待验收 / 已完成 / 挂账）；一批多个小改动合并做完，不按条拆批。

**执行纪律（每批必过，缺一项不许发版）**

1. **症状不是范围**：批注、箭头、截图只当症状。先列「这条缝/这块位移由哪几个表面各画一半」的清单，改动必须覆盖清单全部，清单原文进 commit message。
2. **先见红再改**：几何、形状、裁切类改动，先写一条会红的断言（区域像素扫描或 `GetWindowRgn`），亲眼见红才许动手；没红过的判据只能叫描述，不能叫验收。
3. **矩阵取证**：三皮肤 × 两明暗 × 三档宽（含窄档）至少 6 格，文件名带格位；少一格不许发版，不许用「顺带跑了一张」代替。
4. **语义对账**：每个被改的公式，写下它现在声称的等式（如 `barWidth == width − 2·spaceM − dockReserve`），并让断言守着它；公式与几何不自洽算缺陷，不算风格。
5. **收尾自问**：这批是不是只改了被点名的那一处？是，就退回第 1 条重来。

## 剩余工作全景（2026-12-27）

还剩 **14 条挂账**，待开工 1。B5（4.8.0）把 T-11～T-15、T-20 六条审美决策一次收完；账外项（T-48/T-49/T-50/T-52）与 T-39、T-47 遗留已在 B1 清账。

2026-12-30 功能对账补登五条（T-89～T-93）：都是「文档写『并入某批』、那批标了完成、功能其实没做」的项，此前既不在挂账表也不在待开工表，等于账外。错不在批次拆分，在收口时没有逐条点回执——批次表里点了名，就当成做过了。

## 批次路线（4 批；每批一个版本，一批只出一次包）

| 批 | 版本 | 内容 | 收掉的 ID | 状态 |
| --- | --- | --- | --- | --- |
| B1 | 4.4.0 | 收口 + 对标：像素门禁 / 合规欠账 / 磁盘治理 / 两张差距表 / 上手基线 / 升版出包 | T-40 / T-48 / T-49 / T-31 / T-50 / T-51 / T-52 + T-39、T-47 遗留 | 已完成 |
| B2 | 4.5.0 | 底座与可达：生成式能力表 + 单一状态源 + 命令面板 + 设置项可搜 + 状态可见 + 入口去重 | T-32 / T-29 / T-54 / T-30 / T-33 + T-56、T-57、T-60、T-61 | 已完成 |
| B3a | 4.6.0 | 操作层一段（界面）：控制条按观看连续性重排 + A-B 状态可见 + 媒体库覆盖像素判据 | T-53 / T-58 / T-59 | 已完成 |
| B3b | 4.6.1 | 操作层二段（功能）：拖入语义 + 队列自由 + 控制粒度 + 原生感 + 滚动边界 | T-27 / T-28 / T-34 / T-35 / T-55 | 已完成（五项全清） |
| B4 | 4.7.0 | 媒体库：检索 / 去重 / 最近观看 | T-36 / T-37 | 已完成 |

**压缩省在哪**：原 9 批是 9 次完整发版链（构建 → 官方产物 → 三皮肤取证 → 文档 → 台账 → tag → Release → 交付），固定开销占大头；改 4 批只走 4 次，省 5 次。**代码总量不变，省的是流程开销，不是开发量**——这一点不能自我欺骗。

**B3 拆成 B3a / B3b 的理由**（2026-12-27）：B3a 改的是界面几何，回归面 = 三皮肤 × 两档宽 × 常驻/溢出/循环三态，一处读数不对就整批重拍；B3b 写的是新功能代码。混在一批里，功能段返工会把已验干净的界面段一起拖住重出包。批次总数 4 → 5。

**四条降固定开销的纪律**（不写进批表，写进执行纪律）：

1. 取证只做受影响的皮肤 × 明暗，不默认跑满 18 格矩阵。
2. 文档只改受影响段落，不重写整篇。
3. 新门禁只在「同类缺陷可能再犯」时加，不为每批配一条。
4. 批内允许多次提交，禁止批内多次出包。

**有余力才做，否则直接挂账（不阻塞出包）**：T-92 的跳转列表。T-33 的菜单重排、T-20 的设置窗宽上限已在 B2 / B5 收口。

**B4 已收口**：服务器源两侧解析与单测已通，回写一致性挂 T-56。

## B2 执行方案（4.5.0，开工前定序，按此落地）

顺序固定为「一处声明 → 生成 → 界面取用 → 门禁守」，四个 ID 不是四件独立事，是同一根链的四段：

1. **T-32 一处声明（先做，其余全依赖它）**：`specs/capabilities.tsv` 是唯一声明源（`id / kind / group / scope / keys / zh / en`；`kind=command` 进键位体系与指令面板，`kind=internal` 是不该被搜到的带参内核动作、界面内部入口与取证探针；99 条 = 71 + 28）。构建期由 `tools/gen/gen_capabilities.py` 生成 `build/generated/ActionTable.inc`，`ActionRegistry::actionTable()` 只 include 它，源码里不留第二份；C10（`check_capability_source.py`）守「唯一源 / 声明有实现者 / 无野生 id / 表合法」，动作数门禁与三主题映射表门禁也改读这张表，不再各自解析 cpp。**已全部完成**：半径常量生成到 C++（QML 出真值、C++ 只认具名常量）、`PlayerState` 单一状态源（T-32b）、mpv 属性账本与生成式访问器（`specs/mpv-props.tsv` + C11）。
2. **T-29 命令面板（已完成）**：`Ctrl+K` 唤出，数据只从生成表取（不另写一份清单），72 条动作全部可搜，命中项执行走 `dispatch`。出口判据：15 个高频动作 2 键内可达；改 `specs/capabilities.tsv` 的键位后面板同步显示。
3. **T-30 状态可见（已完成）**：`PlayerState`（C++ 单一状态出口，`src/player/PlayerState.*`，只订阅一次内核信号，`chipKeys()` 是全仓唯一「什么算非默认」判据）+ `StatusChips`（A/C 控制条，B 不摆——右侧检查器已常显音轨/字幕/解码）。出口判据：三皮肤截图里默认态不出现胶囊、非首条音轨出「音轨 2/2」、关字幕后两枚同排且不挤按钮。
4. **T-33 入口去重（已完成）**：右键菜单前 6 项改为「播放 / 从头 / 全屏 / 音轨 / 字幕 / 打开文件」，媒体库并入队列同组；两处「同源不同路」收干净（控制条与右键菜单只发 `showAudioMenu` / `showSubtitleMenu` / `showChapterMenu`；队列「清空」走 `win.action("clearQueue")`）。

新门禁两条：`check_capability_source.py`（C10）——凡在 `ActionRegistry` / 菜单 / 设置页出现而 `specs/capabilities.tsv` 里没有的动作或选项，判红，改动声明文件后未重生成也判红；`check_mpv_props.py`（C11）——属性账本六处同步（声明 / 访问器 / 信号 / 成员 / observe / switch）靠人工守不住，漏一处不报错、只是属性静默不生效，故由门禁守。除这两条不新增其他门禁。

**B3 是内容最重的一批**：四块彼此独立，做不完时的降级顺序是「原生感 → 控制粒度 → 队列自由」（队列自由最贴日常使用，最后降）。降级只改本表状态，不临时改批号。

**批内顺序固定**：改代码 → 门禁 → 官方产物 → 机侧取证 → 文档 → 台账 → 发版 → 清理。批号固定，收尾只改这张表的状态；要调顺序就改表并写理由。

## 待开工

| ID | 内容 | 出口判据 | 状态 |
| --- | --- | --- | --- |
| T-11 | B 的 `barGap` 12 是否收到 ≤8 | 定论入 DESIGN-SYSTEM | 已完成（保 12；B 圆角 8 边线内收 2.34px，1.7px 旧读数作废） |
| T-12 | 卡片档四周 8px 露视频底是否接受 | 定论入 DESIGN-SYSTEM | 已完成（外缝 8 保，缝里即画面） |
| T-13 | C 面板打开时窗控三键是否隐藏 | 定论 + 三皮肤一致 | 已完成（`drawerCovering` 藏三键，C 抽屉机侧图证） |
| T-14 | 队列只读来源出口是否够显眼 | 机侧截图 + 判定 | 已完成（改胶囊「改为我的顺序」，机侧图证） |
| T-15 | 全屏态下入口顺序复核 | 全屏四态截图 | 已完成（媒体库→队列→设置→全屏，四态同序） |
| T-20 | 设置窗宽上限怎么取 | 定论入 DESIGN-SYSTEM | 已完成（上限 ×1.25、内容按设计宽居中；A1280/B1350/C700） |
| T-62 | 4.8.0 Release 的 win exe（CI 66.0MB）与本地打包链产物（59.2MB）不是同一份，机侧取证用的是本地那份 | 同一 commit 双产物对比，或收敛成一条链 | 已完成（`tools\release\verify_release_artifact.ps1`）：根因=部署集合不同、代码同源——解包 CI 66,018,859 B 与本机 59,239,886 B 两份安装器逐文件比，**本地有发布没有 = 0 项**，发布多 33 项 / 26.55 MB 全是 Qt 自带件（32 个 `bin\translations\qt_*.qm` + `bin\opengl32sw.dll` 20,639,888 B；另有 8 个 `$PLUGINSDIR\*` 是 NSIS 引导件），libmpv/libsodium/Qt/CRT 四组哈希两边一致。脚本 SHA256SUMS 校验 → 7z 解包 → 逐文件对账，红只一种（发布缺本地已有文件）；见红自证塞假文件 `bin\ShouldNotExist.dll` → `exit=1`，对 4.8.0 资产跑绿 `exit=0`，`-SmokeShots` 用解包出来的发布产物抓 2 张图证明发的能跑；用法与红/绿判据已写进 runbook 的发布产物对账一节 |
| T-63 | 体验走查脚本长期空转：预检断言钉在已改名的绑定上 + 双字幕样本是手工一次性产物，N 链 N1–N4 三主题双字幕场景不可跑 | 一条命令铺料 + 预检能见红，N1 真出图 | 已完成：断言改钉 `visible: empty.recent.length === 0`（3.7/H3 后真身；注入 `visible: true` → `red_exit=1`，还原 sha 885645458C14）；gen_samples.py 增 24 号双字幕样本（subrip chi 默认 + eng，ffprobe 两轨在）；新增 provision_samples.ps1 一条命令铺 samples+wide-queue+lib-40（幂等，从 C:\ 调 `exit=0`，24/10/40）；同轮钉死三处漂移判据（C 抽屉底内距改钉 `anchors.bottomMargin）。N1 在发布产物上真出图 42,205 B：菜单读到 中文·SRT(默认)/英语·SRT/第二字幕 |
| T-64 | INTERACTION 交互册欠 4.6.1→4.8.0 五条定则 | 补齐且过 docs 预算 | 已完成：新增 D 节五条（队列处处可编辑 / 筛选在列表头上方 / 被抽屉盖住处不留窗控 / 入口顺序不随全屏变 / 设置窗宽度不是硬上限），压 A10 与 C 节口径段，24554 / 24576 B、288 / 300 行，`check_docs.py` 绿 |
| T-65 | 控制条「静置隐藏」三条场景（T2/T4/T6）在本机不可稳定取证：屏 640×480 / 窗 1600×900，真实指针必然落在窗内，进热区控制条就不隐藏；拍成空覆盖层又被防假图守卫拦下 | 发布产物上跑出可用隐藏态图（亮像素 ≤0.02%） |已完成（4.8.1）：发布产物（`release-tree\bin\Palune.exe` 3,385,344 B）上逐主题配对跑——主题 A 两次（`t65-A-1` / `t65-A-2`）、主题 B（`t65-pairB`）、主题 C（`t65-pairC`）全绿，6 场景 0 未拿到截图、判据红 0；`.state.json` 读数 `blankOverlay:true / chromeVisible:false / chromeReveal:0`。首次配对跑时主题 A 判红（`chromeVisible=True chromeReveal=1`、两张对照差 0.06%），同机复跑即绿，当时迅雷 11 个进程在跑 → 负载假红，不是判据错。实现三件：`PALUNE_SHOT_PIN=pointer-away`（QML 两个热区与 C++ `cursorInChromeBand` 读同一个 token）、`PALUNE_SHOT_ALLOW_BLANK=1` 显式许可、每次抓图落 `.state.json` 旁证 |
| T-66 | 体验走查的 A1 冷启动判据拿开发机的绝对 1500ms 当门槛，在这台验证机上必红；而 `-Only "A1-"` 单跑时判定压根没触发（触发条件只写了 J 链），之前的「单跑通过」是假的 | 判据按本机基线判；单跑必须真判 | 已完成：先按「冷读」假设做了丢弃式预热，预热前后 2273 / 2092 / 2482ms 几乎不变 → 冷读假说被实测否掉，差价是 QML 树加载（qtReady→qmlLoaded 稳定 ~1.9s），属机器差异。改为本机基线 2452ms（3 次采样中位数，`tools\qa\baselines\startup.json`，键「机器名|抓图尺寸」）+40%+200ms 容差 + 4000ms 天花板；见红（基线置 800ms → interactive 2546ms 超阈 `exit=1`，报告仍在），见绿（2503 / 2452 / 2358ms ≤ 红阈 3633ms）；触发条件补 A1 |
| T-67 | 走查脚本的判定全在写 `results.json` 之前 throw，一条判据红就把整轮取证带走（第四轮 148 场景只留 141 张图、零判定记录） | 报告先落盘、红项最后 exit | 已完成：红项收集器 + 报告先行，`summary.md` 增「判据红项」段；见红后 `results.json` / `summary.md` 都在。同轮修掉两处判据越界：时长门槛只对 A1 成立（套到所有无文件场景误红 Y2 6928ms / Y22 4924ms，单跑复测 2004 / 2055ms 属长跑瞬时争用），其余场景只把 `startup` 时间轴记进 results；`-Only` 是正则，写 `"A1-,Y2-"` 会一个都不匹配还 exit 0 |
| T-68 | 抓图钩子自退竞态：应用起抓图通道时按「抓图延迟 + 700ms」排了个自退定时器，而抓图本身要先等启动底色淡出（≤6s）再等遮罩 exposed（≤5s）；机器一慢自退先到、窗口开始收，抓图这时才 grabWindow，拿到全透明 → 防假图守卫 exit 3 拒存。2026-12-28 在 4.8.0 发布产物上复现 D24 / I3，日志里「抓图完成，退出进程」比「截图失败」早 8 秒 | 自退排到抓图完成之后；发布产物上 D24 / I3 连跑两次都拿到图 |已完成（4.8.1）：自退改抓图计数（`shotsLeft` / `noteShotDone`，全部落盘后 700ms 才退，`!m_windows` / `!scr` 早退分支也计数）；空帧重抓从固定 3 次（≈2.6s）改墙上时钟 12s 预算，每次重抓前 pump 400ms。发布产物上 D24 / I3 连跑两次全出图：`t68-run8` 7,586ms / 11,445ms，`t68-run9` 7,921ms / 9,764ms，阻塞峰值 605 / 755ms。同一判据在负载下仍会红（旧 4.8.0 产物同样 50% 空帧），根因另立 T-70 |
| T-69 | `<qml/components/EmptyState.qml>` 的「继续上次」行：`coverImageReady` 声明在封面容器 Item 上（L203），却在子项 `TintedIcon` 里被绑定（L196）——QML 不跨父项解析属性，等于每次实例化都抛 `ReferenceError: coverImageReady is not defined`，`visible` 保持默认 true，有封面时占位图标盖在封面之上。2026-12-28 走查 I2 日志实测报错 2 次，QML 门禁与 check_qml 全绿 | 带最近记录启动的日志零 `ReferenceError`；有 coverPath 的条目显示封面而不是占位图标 |已完成（4.8.1）：`visible: !cover.coverImageReady`（属性挂在父项 `cover` 上）。两半证据都拿到——(a) 带最近记录的三个场景日志 `ReferenceError` 计数 0（I2 / H2 / D24 各一轮）；(b) 借 D24 留下的 `thumbs` 缓存建隔离配置目录后抓空态，最近播放行显示彩条封面、不再被占位图标盖住（`t69-cover3-shot.png` 40,034 B） |
| T-70 | GUI 线程同步等 mpv 核心锁：日志里 `mpv 轮询阻塞 329–1953ms` 反复出现，遮罩窗口 12s 内一帧都没出（`截图失败：…等 exposed 13424ms，重抓 11 次/预算 12000ms`）；同一场景在 4.8.0 旧发布产物上同样 50% 空帧 → 抓图空帧与界面卡顿同源，不是 4.8.1 引入 | 静机上 D24 / I3 连跑 5 次全出图，且启动后 15s 内单次阻塞 ≤200ms | 待开工（方案：`MpvClient::poll()` 的 `waitEvent` 与属性读取移出 GUI 线程，或改 mpv wakeup 回调驱动；先补读数再动线程模型） |
| T-71 | 走查判据在非静机下会假红：本轮 T 链主题 A（迅雷 11 进程）、此前 T6（MSBuild 在编译）两次都由外部负载造成，判据本身没错，但跑的人分不出是产品坏还是机器忙 | 走查开跑前自证机器静：CPU 与磁盘占用不达标直接拒跑并说明原因 | 待开工（阈值从 T-70 的阻塞读数里取，不再拍绝对毫秒门槛） |
| T-72 | **B8** 4.8.1 发版与交付：commit `21a4d5f` → tag `4.8.1` → CI 三条工作流（CI / Release / macOS 补发）全绿 → Release 17 资产（win exe、msi、AppImage、deb、rpm、dmg 全在；`latest.json` 已签名 keyId `palune-test`，notes 取 4.8.1 发布说明首段中英） | 下载资产与 `SHA256SUMS` 逐字节一致 | 已完成：win exe 66,021,152 B sha `dcecc22d…6553`，与 `SHA256SUMS` 一致；本地打包链产物 59,242,319 B（同 DP-32 运行时集合差异）；5 张证据图 GET 200 / 字节一致 / `image/png`；台账 DT-2647（负载致假红，先拿旧版产物对照）、DT-2648（QML 跨父项取属性）、DT-2649（`PALUNE_SHOT_GEOM` 是 dump 路径不是尺寸） |
| T-73 | **B9 判据先行**：拖窗撕裂与右侧面板透底在本机没有一条能见红的判据——`T-06 拖窗撕裂` 记的「24 步×6px → 0px」是**程序化 SetWindowPos 循环**，同步是即时的，测不出真拖拽现场；面板透底则从来没有像素判据，只有「把让位带铺不透明底」这条补丁 | 台架一条命令出读数，且对 4.8.1 见红：现役单窗架构下判「播放中同进程顶层可见窗恰好 1 个 + 搬窗每步都落在目标位 + 视频区每帧都有画面」 | 已完成（台架重写）：旧判据测的是「视频窗.x − 覆盖窗.x」，T-74 单窗化之后没有第二个窗可比，旧脚本在现役构建上直接报「找不到视频窗」退出 2——判据本身死了，只会挡住后续取证。换成 `tools/qa/measure_drag_single_window.ps1` 三条：A 播放中同进程顶层可见窗**恰好 1 个**（≥2 判红，说明画面又跑回独立窗）；B 搬窗 24 步去 + 24 步回，每步回读矩形必须落在目标 ±1px，行程不足 40px 直接判台架不成立（不拿「没拖动」冒充「跟得上」）；C 每步抓窗内视频区数颜色种类，<8 记红，抓不到屏则**不判绿**（退出 2 并写清 C 未取证）。红证（4.8.1：`b8\release-tree` 硬链复制 + 补 `opengl32sw.dll` + `QT_OPENGL=software`，否则那棵树起不来）：读到 2 个顶层窗 `Palune` 与 `Palune Video Surface - Palune`，判据红、exit 1。绿证（beta9 打包树 + 1080p 样本）：1 个顶层窗（class `Qt693QWindowOwnDCIcon`）→ A 绿；48 步搬窗 0 步越界 → B 绿；C 因会话锁屏（整屏抓回全黑、`GetForegroundWindow` 为空）未取证，故整轮 exit 2 而非绿。评分器自检 `-SelfTest`：全黑图 1 色、彩色图 1436 色，阈值 8 两边分得开。C 的真机取证转 T-87 挂账 |
| T-74 | **B9** 单窗渲染管线：画面从「第二个顶层原生窗」改成画进同一窗口的场景图（`mpv_render_context` → `QQuickFramebufferObject`），从结构上消灭两窗合成差 | 播放中进程只有 1 个顶层窗（无 `Palune Video Surface`）；播放/暂停/seek/音轨/字幕/截图/A-B 循环全回归绿；T-73 判据转绿；HDR 直通单列挂账不在本批 | 代码已落地、门禁绿（构建绿、`ctest` 29/29、`check_qml`/`check_docs`/`check_chrome_hover` 绿）；单窗成立（1 个顶层窗、无 Video Surface）；**代价：WGL 下 d3d11va 建不出设备，本机（RX580）回落软解**，「自动/硬解」映射为 `auto-safe`，720p 软解约 4.3%。待补：真鼠标拖拽屏上取证（锁屏未解）、4K HEVC 软解读数 |
| T-75 | **B9** 窗口模型收口：Region 分支、syncVideoToNativeRect、WM_MOVING、dockBand 遮洞全部退场 | 仓内旧 Region 拼法归零；让位改纯 QML 布局且面板矩形零桌面像素；三平台 CI 绿 + 出包取证 | 已完成（2026-12-28）：删 squareRight 与 CombineRgn 拼法，check_queue_dock Q7 反向重写；让位态读回无 Region 残留。**面板贴窗缘圆角与描边随后由 T-78 补齐**（T-75 只保证了「不压直角」，没保证「面板自己画圆」）|
| T-76 | 4.9.0-beta1 实测缺陷：A 皮肤右侧「播放队列」面板描边不完整 | 面板外缘四边（含贴窗缘的右/上/下）与卡面描边口径一致，三皮肤逐一核，不允许只在左缝看得见线 | 已完成（2026-12-28）：左缘线改两档都画、取 `borderStrong`，四边闭合；机侧读数 A `x=892` 由 `#FFFFFF` 变 `#BFBFBF`，B/C `x=900` 同值 |
| T-77 | 4.9.0-beta1 实测缺陷（历史欠账）：切到 C 皮肤时设置窗变小、内容被遮挡 | 三皮肤下设置窗几何一致（同一 `settingsDesignWidth` 基数），切皮肤不改变窗口尺寸；机侧取 `--ui-panel settings --ui-theme C` 截图与几何读数 | 已完成（2026-12-28）：`sizeForTheme()` 统一 1020×660、`maxWidthForTheme` 三皮肤同值 1280；新增 `check_settings_geometry.py`（G1 只许一个 `return QSize` 且不按 theme 分叉 / G2 必须 `Q_UNUSED(theme)` / G3 上限不分叉），先见红 3 条再改绿，已进 CI 与发版链。机侧 A/C 两图均 1020×660，C 右侧控件全在窗内|

| T-78 | 4.9.0-beta2 实测：面板贴窗缘时窗口右两角仍是直角；面板描边与控制条描边不是一套 | 窗口圆角必须可验证地切出来；面板四边描边同源，贴窗缘时右两角 = 窗口同心圆角 | 已完成：窗角自装 Region（读回 TL/TR/BL/BR=11）；外框改 borderStrong 环、独立左线退场；细节见 CHANGELOG beta3 |
| T-79 | 4.9.0-beta3 实测（A 皮肤默认浮起卡片）：面板四角读作直角 | 卡片圆角必须看得见，且与窗缘弧严格同心；缝与圆角同出一个 token | 已完成：缝 spaceM→spaceXS、圆角=同心(窗圆角,4)=A8/B4/C14；机侧 1600×900 A 右缘 x=1595（距窗缘 4）、上缘 y=4、右上弧跨 8px；加门禁 Q3b（缝/圆角/chromeReserve 同 token），旧值见红 3 条 |
| T-80 | 4.9.0-beta4 实测：按键高亮做得很粗糙 | 焦点环只在键盘输入后出现（指针按下即解除），不再给鼠标点过的键常挂 2px 强调环；窗控三键补悬停过渡与按下态；门禁 F1～F5 守口径 | 已完成（4.9.0-beta5）：根因是五处控件各拿 `activeFocus` 改自己的 `border.width` + `onClicked` 里 `forceActiveFocus()` → 点过常亮，且与控件 1px 描边抢同边。改法 `qml/components/FocusRing.qml` 叠层 + `uiState.focusRingArmed`（主窗/设置窗事件过滤器写：指针 false、按键 true，QML 只读）；窗控三键补 dur-2 悬停色过渡 + 0.985 按下缩；新门禁 `check_focus_ring.py` F1～F5，`verify_focus_ring_red.py` 5/5 注入判红后逐字节复绿。机侧 1600×900 三皮肤环均只在 `toggleFullscreen` 上出现（A 环直径 32、B/C 同），指针态同帧无环 |
| T-81 | 4.9.0-beta4 实测：播放列表显示逻辑需要优化 | 行信息层级（序号/名称/时长/状态）与分组口径重定，中省略改尾省略并去扩展名，当前项与自动滚动可核；三皮肤机侧取证 | 已完成（4.9.0-beta6）：单目录不切段（`const grouped = order.length > 1`，组头 30px 不再白吃）、组头/行名/最近打开一律 ElideRight（中省略把「Incr...overing」的集号挖掉）、`ToolTip` 只在 `truncated` 时出全名、`followCurrent()` 经 `rowIndexOfQueue()` 换算行号后 `positionViewAtIndex(Contain)` 跟随当前项；新门禁 `check_queue_rows.py` G1～G5，注入 5/5 判红后逐字节复绿；提交 `e8aec1e`、安装包 59,246,620 B（zip 58,811,369 B） |
| T-82 | 4.9.0-beta4 实测：右键菜单完全没做 | Menu 与 Controls Basic 默认切断（highlight/contentItem/内距/勾选位全部自绘），菜单项走同一套令牌；队列行与媒体库行补行级右键 | 已完成（4.9.0-beta7）：自绘 `ContextMenu.qml` + Controls `Menu` 退场；队列行右键四动作（首末行置灰）；高度 = 窗口预算 ∩ 16 行且裁到整行。门禁 G1～G4 与 6/6 会红自证；机侧三帧 1600×900；包 59,251,871 B / zip 58,816,566 B（含 qmllint 门禁修复 `d92a48a`）；提交 `47e81f2`。媒体库行级右键拆到 T-83 |
| T-83 | 媒体库行级右键（拆自 T-82） | `LibraryPanel.qml` 四套 delegate 各给一份右键（播放 / 加入队列 / 资源管理器打开 / 从库移除），共用一个入口、复用已有媒体库 API | 挂账（四套 delegate 坐标与选中态换算成本高于队列单列表，等 T-82 实测反馈再定） |
| T-84 | 4.9.0-beta7 实测：窗口圆角有明显锯齿 | 外框弧改由 DWM 合成画（Win11 只有这条路带抗锯齿），Region 只留作 Win10 兜底；面板/卡片同心链与三皮肤圆角令牌随机制一起重算，不靠补描边遮 | 已完成（beta8）：`applySurfaceShape` 改 DWM 优先 + 前置条件可判（Win11 + `WS_THICKFRAME`/`WS_CAPTION`），设置窗保留 `WS_THICKFRAME` 并接管 `WM_NCCALCSIZE`/`WM_NCPAINT`/`WM_NCACTIVATE`/`WM_NCHITTEST`；外框档 A8/B4/C8（DWM 只有 ROUND 8 / ROUNDSMALL 4），同心链随之 A/C 卡片 8→4、B→直角；门禁：单测 `tst_surface` 4 条（想要 12 也只画 8 / 无框必须回退 / 三皮肤各取档）、D8 改「外框档须与 `SystemChrome.h` 常量同值」、机侧判据 `tools/qa/capture_window_corner.ps1`（判据落在因果上：装了 Region 判硬边、没装 Region 且 DWM 偏好为 `ROUND`/`ROUNDSMALL` 判抗锯齿；角部像素读数只作旁证——它随窗面内容变，同一台机实测颜色数 25～227，卡阈值会误判，脚本先自证非黑帧、再自证裁角处压的是本应用进程的窗）；读数：三皮肤读回 A/C=`ROUND 8`、B=`ROUNDSMALL 4`，均为「无 Region，弧由合成器画」；安装包 `Palune-4.9.0-beta8-win-x64.exe` 59,252,916 B / sha256 `601513ea92b5…`，出包记录 gitCommit=`f5860c9`；`ctest` 30/30 绿（`subtitle_autoselect` 首轮并发偶发红、单跑与复跑均过）；角部像素复测（解锁后补跑，2000×1400、DPI 192）：A/C `ROUND 8`、B `ROUNDSMALL 4`，三皮肤均「无 Region」判 PASS，角部读数 11/17 行（A/C）与 6/9 行（B）边缘出现中间色、直边 0/20 行，角部原图落盘 `D:\palune-qa\t84h\`；同期发现打包缺 `opengl32sw.dll`（无硬件 OpenGL 的机器起不来），另立 T-86 |
| T-85 | 4.9.0-beta1～beta9 九版没有更新日志（release-notes 只到 4.8.1），且中文补齐后仍缺英文通道 | `docs/release-notes/` 每版中英各一份，第一人称写判断与代价，不写悬项；英文对齐 `4.8.1.en.md` 的结构与收尾句 | 已完成：中文 `4.9.0-beta1.md`～`4.9.0-beta9.md` 九份、英文 `4.9.0-beta1.en.md`～`4.9.0-beta9.en.md` 九份，`check_docs` OK。英文按中文逐份对译，判据口径随代码现状走——`beta8` §五第三条原写「颜色数 ≥120 判抗锯齿 / ≤80 判硬边」，T-84 复测实测同机 25～227 色随窗面内容变，阈值会误判，中英一起改成「机制因果判、像素只作旁证」 |
| T-86 | 打包缺 Qt 软件 OpenGL 兜底 `opengl32sw.dll`：硬件 OpenGL 拿不到的机器上应用起不来，只弹「Failed to initialize graphics backend for OpenGL」 | 安装目录带上 `opengl32sw.dll` 并在「硬件 GL 不可用」时自动落到它；出口判据=在一台无硬件 GL 的环境（远程会话/虚拟显示）里冷启动能出画面，日志不再 `Failed to create RHI`；判据写成打包脚本的依赖表项 + 一条机侧探针 | 已完成（4.9.0-beta9）：漏的不是哪台机，是打包链——`windeployqt` 只在这个 exe 直接导入 `opengl32.dll` 时才部署软件光栅器，Palune 走 Qt 自己的 GL 入口于是被跳过；本机 Qt 6.9.3 的 `bin` 也没有该文件，而 CI 的 aqt Qt 有，所以「CI 绿」一直掩盖本地包的这个缺（发布的正是本地包）。改法：CMake 安装阶段显式落位，取文件顺序「所用 Qt 的 `bin` → `third_party/opengl-sw`」，两处都没有 `FATAL_ERROR` 拒绝出包；`package_windows.ps1` 安装树白名单加该项、`build-record.json` 的 `runtimeDeps` 记字节与 sha256（20,639,888 B / `b04de454…`）；DLL 不入库，来源与校验值进 `third_party/MANIFEST.md`（取自 Qt 6.8.3 安装包，本机没有 6.9.3 的同名文件；它不是 Qt 的 C++ 库，不参与 ABI）。判据 `tools/qa/probe_software_gl.ps1`：DLL 在位 + 两轮启动（强制 `QT_OPENGL=software` / 不设变量自动兜底）都必须由应用自己写出窗口帧 + 日志不得出现 GL 初始化失败原话，颜色众数只作旁证。读数（本机无硬件 GL，2000×1400）：强制轮 1,411,150 B / 268 色、自动轮 1,731,106 B / 355 色，判 PASS；红轮用硬链复制同一安装树只去掉该 DLL，读回 `Failed to load opengl32sw` / `Failed to create RHI` 且无窗口帧，判 FAIL（exit 1，会红验证）。打包树复跑同一探针亦 PASS。安装包 `Palune-4.9.0-beta9-win-x64.exe` 64,729,003 B / sha256 `e9c8622d…`（比 beta8 +5,475,987 B，即该 DLL 经 NSIS 压缩后的体积）；`ctest` 30/30 绿。另修 `windeployqt` 偶发返回 1 却只剩一个退出码的问题（把它的输出带进报错）。未测：软件光栅器下的帧率与 4K 软解读数——这台机硬件 GL 本就不可用，测出来不代表正常机器 |
| T-87 | T-73 的 C 判据（搬窗期间视频区像素）在本机会话里取不到证：`CopyFromScreen` 整屏全黑、`GetForegroundWindow` 返回空——锁屏或没有可交互桌面，像素判据没有样本 | 桌面会话可用时对 beta9 打包树跑 `pwsh -NoProfile -File tools\qa\measure_drag_single_window.ps1 -Exe <bbin\Palune.exe> -Media <1080p 样本>`，24 步每步视频区颜色数 ≥8，整轮退出 0 | 挂账（台架已就绪，解锁后一条命令出读数；在此之前不允许把「A/B 绿」当整条判据绿） |
| T-88 | 英文发版说明建好了通道却没有配对判据：3.8.0 起更新提示从 `<版本>.en.md` 取英文说明，但没有任何门禁要求这份文件存在，取不到就静默退回「只显示版本号」——中文界面完全正常，只有英文界面看得出来，4.9.0-beta1～beta9 九版就这样空转了一个系列 | `check_docs.py` 增加 D5：3.8.0 及以后的每份 `docs/release-notes/X.md` 必须有 `X.en.md`，反过来单独立一份 `.en.md` 也判红 | 已完成：`check_docs.py` 加 D5（`EN_NOTES_SINCE=(3,8,0)`），会红验证用临时移走 `4.9.0-beta5.en.md` → exit 1 报 `D5 4.9.0-beta5.md 缺英文版`，还原后 exit 0；现存 3.8.0～4.9.0-beta9 全部配对，1.0.0～3.7.0 的历史版不受此约束 |
| T-89 | **功能对账欠账**：随机播放。`PRODUCT.md` §3.4 把它记成「要做（并入 T-28 队列自由）」，T-28 已标完成、功能实际没有：全仓 `shuffle`/`randomOrder`/`randomize` 只命中 `JellyfinAdapter` 一处且与队列无关 | 队列有可见的「随机」开关（三皮肤入口 + 键位 + 命令面板三处同一 `actionId`），开启后前进序随机且一轮内不重复、`nextEpisode` 走同一序；关闭即回原序并保留当前项；`tst_playqueue` 增随机态用例（一轮不重复 / 关掉后序恢复） | 挂账（对账查出：口径写「并入已完成批次」，但批次收口时没逐条点回执，导致功能静默丢失；本身是独立小件，不阻塞任何在途批） |
| T-90 | **功能对账欠账**：外挂音轨。`PRODUCT.md` §3.1 记「要做（小件并入 B3）」，B3b 已交付 4.6.1、功能未做：`addAudioFile`/`audio-file` 全仓 0 命中 | 菜单与命令面板可挂外部音轨文件；挂上后音轨菜单出现该轨且可切，卸载后回内嵌轨；多文件挂载顺序稳定；单测 1 例（挂载 → 切换 → 卸载）+ 机侧截图 | 挂账（同 T-89 的漏账原因；需要与「字幕外挂」共用一套选文件与记忆逻辑，不宜单独赶） |
| T-91 | **功能对账欠账**：按帧号跳转。`PRODUCT.md` 记「并入 T-34 控制粒度」，T-34 已完成但只有逐帧 `frameStep`，没有「跳到第 N 帧」；`seekFrame` 全仓 0 命中 | 命令面板与键位提供「跳到指定帧」，输入帧号后 `time-pos` 落在 `frame/fps` ±1 帧内；越界帧号夹到 `[0, 帧总数-1]`；单测覆盖换算与夹取 | 挂账（mpv 行为层剩下的三条「要做」里它最便宜，只差一个帧号→时间的位置换算；但要先把「帧率未知时降级成按秒跳」的口径定下来） |
| T-92 | **功能对账欠账**：跳转列表。T-35 完成说明写「跳转列表挂账」，但挂账表里没有这一行，等于账外项 | Win 任务栏右键出现「最近的媒体」≥5 条，点开即播；清单随最近播放更新且重启后仍在；macOS/Linux 不做要在 `PRODUCT.md` 写明 | 挂账（只是漏登，不是新判断：`JumpList`/`ICustomDestinationList` 全仓 0 命中，功能从未开工） |
| T-93 | **功能对账欠账 + 文档误标**：进度条悬停缩略图预览。`PRODUCT.md` §3.1 判「有（`ThumbnailProvider`）已对齐」，实际该 provider 只被 `MediaLibraryService` 当封面缓存用，`SeekBar.qml` 悬停只有时间气泡，没有帧图 | 二选一落定：做——悬停 seek 条 300ms 后出该时间点帧图，缓存按「文件 + 时间桶」复用且有上限；不做——`PRODUCT.md` 该行改判「不做」并写清代价（按时间点抓帧要独立的解码实例） | 挂账（先把判定改对，做不做是取舍；这条也是本轮对账里唯一「文档说有、代码没有、还被标成已对齐」的项） |

| T-27 | **B3** 拖入语义可配：默认立即播放、`Shift` 追加队列；列表文件（m3u/m3u8）按列表展开 | 三皮肤实机：拖 1 个文件立即播；`Shift` 拖 3 个只入队不打断当前；拖 m3u8 展开 N 项 | 已完成（4.6.1 已发布）：偏好 `playback.dropAction`（`play`/`append`，坏值归 `play`）+ Shift 取反由纯函数 `dropAppendOnly` 定档；`readPlaylist` 展开 m3u/m3u8（跳 `#` 行、相对路径按列表目录解析、`file://` 转本地、网络地址原样留），空列表退回原文件交 mpv 报错；设置页播放页新增「拖入文件时」两档；单测 3 例（展开 / 空列表回退 / 四组合定档），红验证把 `shiftHeld ? !append : append` 改成双向 `append` → `red_exit=1`，还原 `green_exit=0`；i18n 1083 条 / 124135 B；三皮肤证据 `t27\{a,b,c}-1600-dropaction.png`（页尾落点 `settings-scroll-end` 才拍得到该行） |
| T-28 | **B3** 队列自由：拖拽排序、多选删除、保存/载入 m3u8；只读来源降级为「来源标记」不再锁编辑 | 实机：拖拽换序后实际播放顺序随动；存 m3u8 再载入项序一致；只读镜像项仍标来源但可排序 | 已完成（4.6.1 已发布）：`source` 降级为来源标记——`append`/`removeAt`/`moveUp`/`moveDown`/`sortByName`/`clear` 全部去掉 `readOnly()` 早退，`readOnly()` 只供界面显示「来自媒体库」；新增 `moveTo(from,to)`（`to` 夹到 `[0,count-1]`，当前项按 path 重定位）、`removeMany`（去重 + 只留合法下标 + 降序一次删，一次 changed 一次写盘，当前项 `qBound` 与 `removeAt` 同落点）、`saveM3u`/`loadM3u`（`#EXTM3U` + `#EXTINF:-1,`，本地写绝对路径，载入按列表目录解相对路径）、`saveAny`/`loadAny`（先看 64 字节头是否 `#EXTM3U` 再退扩展名，存载对话框同序 `*.m3u8 *.m3u` → `*.json`）；`WindowController::openSeries` 让「同剧再挑一集」只 `setCurrentIndex` 不重建队列（否则刚拖好的顺序一选集就回到剧集序）；面板加多选（Ctrl 切换 / Shift 范围 / 普通点击清选）与拖拽插入线，删除选中独立成「已选 N 项 · 删除 · 取消选择」一条，避免与「清空队列」两个同款垃圾桶并排误点；单测 18 例（新增 `moveToKeepsCurrentAndOrder`/`removeManyIsAtomic`/`m3u8RoundTrip`/`m3uResolvesRelativePaths`，`sourceLocksEditingUntilAdopted` 反向改写为 `sourceStaysEditableUntilMarkCleared`），红验证把降序 `std::sort` 改升序 → `red_exit=-1073741819`（0xC0000005 越界崩溃被抓住），还原 `green_exit=0`；i18n 1094 条 / 126084 B；证据 `t28\{a,b,c}-1600-queue-select.png`（e01/e03 描边 + 多选条）与 `t28\{a,b,c}-1600-queue-drag.png`（e04 淡到 0.45 的拖动源 + 插入线落在 e02 上缘，像素核验 accent `207,160,106` 各有 2 行）。插入线两次拍不到后改向：从「ListView 外层浮层 + 内容坐标 − contentY 算 y」搬进 delegate 自身，只由 `dropTo` 决定顶/底，不再有任何一层 clip 或布局能接管它的坐标 |
| T-54 | **B2** 设置项并入命令面板：面板结果分「动作 / 设置」两类，设置类运行期向设置窗要索引（行文案的唯一真身在 `SettingRow`，不抄进 `capabilities.tsv`），选中即打开设置窗、切到该页、滚到该行并高亮 | 面板搜「硬件」能同时给出动作与设置项；执行设置项后设置窗停在该页且目标行高亮；面板与设置页的行文案一致（改一处两边都变）；门禁判「面板不得出现设置项字面量」 | 已完成（4.5.0，见已完成表） |
| T-30 | **B2** 控制条图标语义与状态可见：hover 名称、队列/网格图标去重、常显状态（音量/轨道/速度/解码） | 三皮肤截图：8 个图标各带名称；状态区读数与内核属性一致 | 已完成（4.5.0，见已完成表） |
| T-32 | **B2** 能力表与状态中心：`MpvClient` 由手写三十来项属性扩成**生成式能力表**（构建期从 mpv 的 option/property 清单生成 C++ 访问器 + QML 侧统一入口），并建 `PlayerState` 单一状态源（一次订阅、多处消费） | 属性账本覆盖全部 36 项（simple 3 生成 / manual 33 手写留账）；新增纯镜像标量只改 `specs/mpv-props.tsv` 一行；C11 六判逐条会红自证；`PlayerState` 被 ≥3 处消费且无重复订阅 | 已完成（2026-12-27）：①半径面真身是 `qml/tokens/Tokens.qml` 不是 `SurfaceShape.h`，方向也相反——QML 出真值、生成到 C++，C++ 不再写字面量 8/18/12 改 `RadiusTokens::s/m/l`，D8 扩三判并逐条会红；②mpv 属性账本 `specs/mpv-props.tsv`（8 列 36 行）+ `tools/gen/gen_mpv_props.py` 生成 `MpvProps.inc`（X-macro 清单 + 观察 id 从 100 起，生成项与手写 `ObservedProperty` 同一枚举类型故无需 cast），`.h` 五个展开器接声明/访问器/信号/成员/枚举位，`.cpp` 三个展开器接 setter/observe/switch 分支；C11 守「手写属性都有账 / manual 行都有实现者 / 生成项不与手写项或手写 observe 撞车 / 三处消费都接线」，4 注入会红 4/4、恢复后 SHA256 一致；③生成率口径修正：原写「生成表覆盖 ≥90%」不成立——带副作用的属性（`duration` 判直播、`track-list` 刷轨表、`live`/`available` 是计算值）生成器表达不了，硬塞进去会把逻辑撕成两半，故按「全部有账 + 纯镜像标量全生成」交付 |
| T-33 | **B2** 右键菜单按频次重排（前 6 项覆盖日常动作）+ 媒体库/队列两入口去重（图标与命名不同形）；顺带收两处「同源不同路」：控制条音轨/字幕键 `actionId` 写 `showAudioMenu`/`showSubtitleMenu`、实际派发 `showTrackMenu`；队列「清空」按钮直接调 `queue.clear()`、快捷键走 `action("clearQueue")` | 菜单前 6 项清单入文档；两入口图标三皮肤下互不同形（截图）；上面两处各只剩一个名字、一条路径 | 已完成（4.5.0，见已完成表） |
| T-55 | **B3** 设置页滚动上缘硬切：内容滚到中间时，视口上缘露出前一屏卡片的「半截」（4.5.0 取证 `pal-set-7.png` 里「缓存与索引占用」标题上方那条浅带即为它） | 三皮肤下滚到中间：上缘不出现被切断的卡片残片；口径写进 DESIGN-SYSTEM 的滚动视口边界一节 | 已完成（4.6.1）：视口上下缘各 16（`spaceXL`）陷进面板底色的收边，贴边 40% 全遮 + 后 60% 淡出，只在「该侧还有内容可滚」时出现；底色取 `viewportBase`（独立窗 `panelElevated` / 浮层 `layerCard`），右缘让开滚动条 8。证伪对照见 `t55\a-1600-set-scroll.png`（收边）vs `t55\a-1600-set-scroll-nofade.png`（关掉同位置，布局卡残片边缘锐利可见），另 `b/c-1600-set-scroll`、`a/c-1600-set-deep`、`a-1100-set-scroll` 六张；口径落 DESIGN-SYSTEM 的「滚动视口边界」一节 |
| T-53 | **B3** 控制条按观看连续性重排：把「跳片头 / 上一集 / 下一集」放进按钮组，把低频动作（章节 / 画面比例 / A-B 循环）收进溢出菜单，按钮组顺序按追剧动线而不是按功能分类 | 三皮肤控制条同序；跳片头与下一集各有按钮且 hover 带名称；溢出菜单含全部低频项；像素门禁加一条按钮组顺序断言 | 已完成（4.6.0）：三皮肤走带 = 播放 → −10 → +10 → 上一集 → 下一集 → 跳片头 → 音量 → ⋯ → 音轨/字幕/媒体库/队列/设置/全屏；`check_action_parity.py` 新增「三皮肤 transport 出现顺序 == `action_map.transport`」，`verify_action_order_red.py` 打乱 LayoutC 必红、还原逐字节一致；常驻成本收敛 `permanentCost`（9 枚 408px）三布局不再各写一份；`chipsActive` 让空状态带不占位；收票顺序改 speed→status→panels→tracks→volume；证据 `D:\palune-qa\b3\` 8 张（1600 三皮肤常驻/溢出 + 1100 两档） |
| T-34 | **B3** 控制粒度：连拍截图 / A-B 区间片段导出（精确剪切）、画面实时调整（亮度/对比/饱和即时生效）、音频输出设备切换、速度预设 + 0.1 步进 | 四项各有实机取证；片段导出产物可播、时长与 A-B 区间误差 ≤1s；速度步进读数逐档可核 | 已完成（4.6.1）：导出改独立 libmpv 实例 libx264+aac 重编码（本机 libmpv 无 copy 编码），2s 区间产物 593769 B、Palune 打开 00:02/00:02；三皮肤回执与菜单行取证 |
| T-35 | **B3** 原生感：迷你模式升级为真 PiP（无边框、贴角吸附、几何记忆）、任务栏缩略图三键（上一集/播放暂停/下一集）、跳转列表（最近文件） | 三皮肤 + 任务栏三键点击生效；PiP↔主窗切换不丢位置；跳转列表项点开即播 | 已完成（4.6.1）：贴角吸附 `PipSnap` 阈值 24、停手 220ms，单测 8 例（红验证 3 红复绿）；任务栏三键 `ITaskbarList3`+手绘 HICON；640×480 实机：右下 6px→220,196、中央 100,100 不动、距边 60 不动、左上 10→0,0、贴左 8→0,60，尺寸恒 420×236；三键 id=2/3/1 → playPause/nextEpisode/prevEpisode；跳转列表挂账 |
| T-36 | **B4** 媒体库闭环：首屏「接着看」（本地 + Jellyfin/Plex 混排）、自动下一集与跳片头联动、进度回写可在服务器端读到 | 跨源混排按最近观看排序；服务器端进度读数与客户端一致；连播两集无需手动 | 已完成（4.7.0）：排序加「最近观看」（按 `lastPlayedMs`，本地排后）；连播/跳片头为 4.4 起既有；回写一致性挂 T-56 |
| T-37 | **B4** 媒体库检索：库内搜索、按类型/年份/演员筛选、跨源统一列表（本地与服务器同一条时间线） | 给定关键词与筛选组合的命中集可核对；同片本地与远程只出现一条（去重口径入文档） | 已完成（4.7.0）：三档下拉 + 搜索扩到演员/类型/年份；副行写年份·类型、演员进悬停；去重口径见 4.7.0 发行说明；`tst_media_server` 43 passed；造数 3/1/2/2、「迷宫」只一条 |
| T-58 | **B3** A-B 循环的状态可见与出口：A 皮肤控制条有 `abLoopClear` 条件按钮（兼作「循环中」状态灯），B/C 只有进度条上的 A/B 两点标记，循环进行中缺显性信号与一键取消 | 三皮肤循环激活态截图各一张：都能看出「正在循环」并各有一处一键取消出口（控制条或状态带） | 已完成（4.6.0）：真值单点 `PlayerState::abLoopActive`，三处出口——控制条「⋯」点亮、状态带「A-B 循环」胶囊（点即取消）、菜单项改「取消 A-B 循环」+ 时间范围；三皮肤证据 `b3\a-1600-abloop.png`（胶囊 + ⋯ 点亮）、`b3b\c-1600-abloop.png`、`b3\b-1600-abloop-menu.png`（B 无状态带，出口 = ⋯ 点亮 + 菜单项）；顺带修「跳片头」压暗判据（原按 `chapters.length > 0`，实际生效条件是 `prefs.introSkipSeconds`） |
| T-59 | **B3** 媒体库覆盖态的像素判据缺口：C9 八个场景没有一个是「媒体库打开 → chrome 全隐」，该形态目前零断言守护（C 队列让位态已由 `bar-stops-before-panel` / `pill-stays` 覆盖） | C9 增 1 场景（媒体库覆盖态：控制条全隐、面板不透明、边界读数）；新断言注入造红自证一次 | 已完成（4.6.0）：C9 → 9 场景 / 54 断言，新增 `C-dark-library`（左沿 160、面板不透明、左侧 160px 舞台不被侵入、胶囊与控制条一并退出）；`capture()` 支持 `shot.library` 自己写 `library.enabled`（全新配置默认关库，否则 `openLibrary` 被拦成空窗）；注入 `coverWidth=100%` 造红 4 条、还原后 9 场景全绿 |

## 挂账（已知、本批不做）

| ID | 内容 | 原因 |
| --- | --- | --- |
| T-16 | 设置页 `SettingSegments` 的 `cellWidth` 绑定循环告警 | 既有噪声，不阻塞观感 |
| T-25 | 读用户 `mpv.conf` / `input.conf` 并映射动作名 | **方向已否**（2026-12-26）：本产品不是 mpv 配置的壳，mpv 生态只作可选高级出口，不进主线 |
| T-26 | `input.conf` 导入导出 + 动作名双向映射 | 同 T-25，随方向一起挂账 |
| T-17 | 320px 宽下设置行标签被下拉盖住 | 产品不可达尺寸 |
| T-18 | macOS 补发 job 偶发 cancelled | 平台侧，重跑即好 |
| T-19 | C 560 窄窗「界面动效」段末档文字贴边 | 4.3.3 与 4.3.4 双版本截图一致，既有非回归 |
| T-56 | 服务器端进度回写与客户端读数一致 | 本机 8096/32400 不可达、无 jellyfin/plex 进程、无 docker、上游 Jellyfin 无 Windows 资产，无法真机取证 |

## 已完成

| ID | 内容 | 读数 / 版本 |
| --- | --- | --- |
| T-05 | 最小化 → 任务栏恢复丢右列与控制条 | 4.3.3：`视频窗 vis=1 紧贴窗下=1 m_minimized=0`，三皮肤两路径 |
| T-06 | 拖窗闪烁 / 撕裂 / 透底 | 4.3.3：24 步×6px 最大错位 144px → **0px**，三皮肤 |
| T-07 | 走查钩子登记（`taskbarMinimize` 等） | 4.3.3，`kLegacyIds` 已登记 |
| T-08 | 4.3.3 发版与交付 | CI `51900225899` 绿 → tag `4.3.3` → Release `498075542`（17 资产） |
| T-09 | 设置页内容列未随宽（右侧一块空白） | 4.3.4：A 1020 内容列右缘 833 → **≈980**；A 1160 → **≈1120**；`setMaximumWidth` 生效 |
| T-10 | A 队列卡片档 chrome 右缘与队列列之间 8px 缝读成凹口 | 4.3.4：控制条右缘 **1211** / 卡片左缘 **1212**，缝 **0**（4.3.3 为 8px）；B 顶栏 0..1219 / 列左缘 1220，缝 0 |
| T-21 | 4.3.4 发版与交付 | CI `51908387234` 绿 → tag `4.3.4`（→ `0b24e06`）→ Release `498126868`（16 资产）；官方包 81,247,922 B sha `AE42C964…`；台账 DT-2377 / WT-725 |
| T-22 | 右侧栏显示时画面与列之间的接缝要连续（交界处不留圆角缺口） | 4.3.5：让位态视频窗 `rgnType=3` 左上/左下在区外、右上/右下在区内（左圆右直）；卡片左缘各行起点恒 **1212**（直角）、右缘收弧 4；队列关闭态两窗 `rgnType=0` 不变 |
| T-23 | A 控制栏让位右侧栏后要保住间距，且与左缘同值 | 4.3.5：A 1600 浅 控制条右缘 **1203** → 让位带 **1204..1211**（8）→ 卡片 **1212**；左缘窗缝 8，两侧同值 |
| T-24 | 4.3.5 发版与交付 | CI `51925095866` 五 job 绿 → tag `4.3.5` → Release `498237664`（16 资产）；官方包 81,225,656 B sha `AEB3FF2C…D61278`；台账 `DT-2389` / `WT-728` / `WT-729` |
| T-38 | 单一几何真值 `LayoutMetrics.js` | 4.4.0：`qml/components/LayoutMetrics.js`（`yieldWidth`/`chromeRightGap`/`barWidth`/`videoInsetRight`）上线；`LayoutA` 6 处就地算式归零，`Main.dockInsetRight`、`LayoutB/C.columnReserve` 同源；门禁 C1/C2 从 6 处 + 3 族降到 **0**；读数 A 1600 浅 条 9..1203 / 让位带 1204..1211(8) / 卡片 1212 / 左缝 8，队列关闭态 9..1591 右缝 8 |
| T-42 | 复用门禁 `check_catalog.py` | 4.4.0：C1 壳层几何 / C2 让位 token 族 / C3 裸按钮 / C4 写死配色 / C5 目录漂移；五类各注入一条均可判红，首轮红单 6 处 + 3 族，收敛后全绿；`check_queue_dock.py` Q7 同步改判 `LayoutMetrics.chromeRightGap` |
| T-45 | **4.4.0 设计基线** 历史文档清仓：`docs/archive/` 10 份冻结文档整批移出仓库（原文按锚点提交 `3b78640` 可取回，本机副本 `D:\palune-qa\archive\palune-docs\`），仓库只留 `docs/HISTORY.md` 一份索引；`check_docs.py` 的 D2 白名单删掉 `archive` 目录并加 `HISTORY.md`，D3 豁免改为 `docs/HISTORY.md` | `docs/` 总体积 1,439,660 B → **615,454 B**（移出 830,937 B）；`docs/archive/` 已不存在，重建会被 D2 判红；13 处指针改指向 HISTORY；19 个门禁全绿 ；2026-12-26 完成 |
| T-31 | 上手基线 6 项：口径改为「入口 + 最少操作数」，秒数作废 | 4.4.0：`actionTable()` 71 条（64 条有默认键）/ 预设 40 条；控制条 A13 B14 C12，A 按动作去重触达 13 条（18%）；跳片头只有 `I`、下一集只有 `N` → T-53；表在 `INTERACTION.md` 第 C 节；顺带纠「曾把两表行数合计写成 111」并加 `check_action_count.py` |
| T-39 | 形状适配层 `SurfaceShape` 成唯一落笔点 | 4.4.0：`WindowController` 68 行实现→16 行声明；`CreateRoundRectRgn`/`SetWindowRgn`/`CombineRgn` 全仓只剩该文件 5 处；C7 守（白名单清空即红）；遗留「两端同文件」并入 T-32 |
| T-40 | 像素回归门禁 C9：只存读数不存图 | 4.4.0：`check_pixels.py` + `pixel_baseline.json`，8 场景 **49 条断言**；关系型/指纹型分开；两种造红验过（抹 300px → 5 条红带坐标；容差放大 → 自检红） |
| T-46 | 窗口形状真身读数 `PALUNE_SHOT_RGN` | 4.4.0：整屏截图通道作废（DWM 下 `grabWindow(0)` 只回壁纸，且主屏 640×480 装不下 1600×900）；改读四角半径：让位态 A `1212x900 TL=7 TR=0 BL=7 BR=0`、C `1220x900` 同型 |
| T-47 | QML 表面几何读数 `PALUNE_SHOT_GEOM` | 4.4.0：沿可视子树（`childItems()`）遍历，走 QObject 树一个 `LayoutA` 都找不到；读数 A 关 8/8、开 8/8（条右缘 1204 / 卡片 1212）、B 12/12、C 310/310；**查出真缺陷**：`reveal` 用 binding 驱动使动画收不了尾、缝在 8~16 漂，改 `onWantChanged` 后 `queueDock x=1212 右缝=8`；`check_chrome_seam.py` S2/S3 守 |
| T-41 | 结构目录：一件东西一个家 | 4.4.0：§8 文件级归属 **50 / 50**（42 qml + 8 js），无「结构外」豁免；C6 按全量文件核对，注入删一行即红 |
| T-43 | 壳层搬迁 —— **判据本身是错的，纠错关闭** | 4.4.0：算式归零已由 T-38 达成；结构合并不该做（A 跨全窗只右让位 / B 通栏+浮卡 / C 居中胶囊结构本就不同），改按条型分三型接缝判据 |
| T-44 | 文档职责边界与瘦身 | 4.4.0：`docs/` 顶层 15→7 份 + `decisions/` 4 份 ADR；ARCHITECTURE 1266→580 行、DESIGN-SYSTEM 956→680；`check_docs.py` 红单 56→**0** |
| T-48 | 对标基线 31 项 + 内核行为 10 项 | 4.4.0：`PRODUCT.md` 第 3 节；已更好 8 / 已对齐 13 / 要做 8 / 不做 3；结论推翻「缺功能所以难用」——缺口是「找不到」与「看不出状态」 |
| T-49 | mpv 行为层 10 项（不做配置壳，只比行为） | 4.4.0：`PRODUCT.md` 3.4；`osd-level` 整层关掉属换实现、`secondary-sub-delay` 两轨独立更细；`--vf`/`--af` 任意链判不做 |
| T-50 | 合规欠账三件（设计稿登记 / 引用二值 / 设置页拆不拆） | 4.4.0：5 份设计稿登记并声明「门禁不覆盖 design/」；**撤销错判**——`AdjustOsd`/`StackBar` 都是活代码，顺带校准 §7 表 12 项引用数；新增 C8 只判 0 与非 0；SettingsPanel 不拆（三条触发条件入 §9.1） |
| T-51 | 磁盘与仓库治理 | 4.4.0：`qa/runtime/` 1,830.2 MB / 4,537 文件删；`qa/evidence/` 151.6 MB 与 `.git` 0.15 GB 留（断审计链 / 废 tag 成本更大）；仓库 3.11 GB → **1.33 GB**；空间读数不单调，写入方未证实不推测 |
| T-52 | 4.4.0 升版与出包 | CI `51964147831` 五 job 绿 → tag `4.4.0`（`baf3163`）→ Release `498547924` **16 资产**；win exe 65,965,830 B sha `2c9fda84…`、msi 88,194,442 B；`latest.json` 3,337 B version 4.4.0；匿名 HEAD 200 与本地字节一致；macOS dmg 补发首轮 cancelled（runner 未分到）已 rerun |
| T-29 | **B2** 命令面板 `Ctrl+K`：搜动作与键位，回车执行 | 4.5.0：72 条动作全部可搜（29 条 internal 不入面板）；空查询按 `specs/capabilities.tsv` 的 `rank` 出高频 15 条；C10-5 守「面板不写动作 id」；三皮肤 + 筛选（7 条）+ 滚动（down×9 到底）+ 执行（screenshot → OSD 回执）五张取证；选中态改 `ListView.isCurrentItem`（手写 `index === current` 会把高亮留在视觉首行）；新增 internal 探针 `paletteProbe`；台账 DT-2486 / DT-2487 |
| T-54 | **B2** 设置项并入命令面板 | 索引由 `SettingsPanel.paletteEntries` 现算（105 行），C++ 只转发、面板只消费，**未抄进 `capabilities.tsv`**；C10-5 增判「必须走 `win.settingEntries()`」并自证会红；设置项上限 8 条；顺带修「未传 `PALUNE_SETTINGS_PAGE` 就按 0 覆盖页号」的假绿。取证 `pal-set-7.png`（页 8 / 滚动 306 / 行高亮）；台账 DT-2488 |
| T-32b | **B2** `PlayerState` 单一状态源 | `src/player/PlayerState.*`：33 个内核属性收敛成 13 个界面读法，构造时只 connect 一次；`chipKeys()` 定义「非默认状态」；context property **不能叫 `state`**（QML `Item.state` 会遮蔽）；C10-6a 守「`StatusChips` 不得直读 `player.`」并自证会红（先剥注释，否则判据把自己说明文字判红） |
| T-30 | **B2** 状态提示带 | `qml/components/StatusChips.qml`：最多 2 枚、只显示非默认、点击分派 toggleSubtitle / showAudioMenu / openSettings；容量账本 `statusCost` 104 + `statusMoreCost` 66 两档点票（**不许再往 `permanentWidth` 预扣**，双重收费会把 B 的状态带挤没）；B 传 `chips: false`（检查器已常显同一事实）；C10-6b 守 qml 资源登记（本轮实测漏登记 → `--qml-check exit 2`）。取证 6 张 |
| T-33 | **B2** 入口去重与同名同路 | 4.5.0：右键菜单前 6 项 = 播放 / 从头 / 全屏 / 音轨 / 字幕 / 打开文件（窗口置顶、迷你模式降到第二组），媒体库从底部杂项挪到队列同组；`showAudioMenu` / `showSubtitleMenu` / `showChapterMenu` 三处 QML 不再直派 `showTrackMenu`（声明名 = 派发名）；队列「清空」改走 `win.action("clearQueue")`，与快捷键同一条路径（原来按钮那条不刷新来源态，清了队列界面还显示旧当前项） |
| T-56 | **B2** C9 像素门禁的三条假红与一条真缺陷 | ①`capture()` 收 `scene` 却按 `shot` 取值 → `--exe` 直跑分支必 `KeyError`，「绿」全靠 `--shots` 复用旧图；②默认 `PALUNE_SHOT_DELAY=5000` 截到过渡帧；③`chrome-hover` pin 不够、要关掉 Behavior；④**真缺陷**：启动遮罩靠渲染循环推进，窗口被遮挡时淡出停在中途并永久挂着 → 兜底轮询 2.5s 自收 + 400ms guard；⑤C 队列两条「chrome 全隐」判据归属错误（那是覆盖式媒体库行为），改判「控制条止于面板左侧 + 左上胶囊仍在」。`--exe` 直跑 8 场景 49 断言连跑两次全绿 |
| T-57 | **B2 前置** UFA 界面自查与功能对账 | 101 动作 / 72 command **0 零入口**、键位冲突 0、105 条设置行全进搜索索引、三皮肤控制条 `actionId` 12 项同集；自纠三处判据口径（全量 grep 当入口 / 兼容路由名当漏派发 / 编号正则误算重号）；发现真问题 → T-58 / T-59 |
| T-60 | **B2 发版前置** QML 门禁的假绿（台账 WT-741） | `Start-Process -ArgumentList` 不给含空格路径加引号 → 路径被切碎、qmllint 一个文件没扫却 `exit 0`。修四条：路径自加引号、数不到 `.qml` 判 `exit 6`、版本不符判 `exit 5`、新增 `-SkipLint` 自证；`verify_qml_gate_red.py` 4/4 PASS |
| T-61 | **B2** 4.5.0 升版与出包 | 4.5.0：CI `52042724125` 绿 → tag `4.5.0` → Release `499098403`（17 资产）；win exe 65,979,980 B sha `af378c2b…ec90`；`latest.json` 版本字段在 `payload.` 下；`check_release_lag` OK；macOS 首轮 cancelled 已 rerun |
| T-62 | **B3a** 4.6.0 升版与出包 | 4.6.0：CI `52052120381` 绿 → tag `4.6.0` → Release `499158685`（16 资产）；win exe 65,983,368 B sha `ddd90128…92c1`，下载核验与 `SHA256SUMS` 一致。本地出包踩 DT-1030 同坑（改 `VERSION` 后必须重跑 configure）；`cpack` 依赖 PATH 带 CMake bin |
