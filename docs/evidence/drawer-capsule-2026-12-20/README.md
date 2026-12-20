# C 主题媒体库抽屉：底部让开控制条胶囊（2026-12-20）

## 结论

C 的媒体库是**全高抽屉**（宽 = 窗口 × 0.76），控制条胶囊画在它上层。改前抽屉内容一直铺到窗口底边，滚到底的最后两三行永远压在胶囊下面——读不到，也点不到。现在抽屉内容按 `tokens.capsuleBandAt(compact)`（非紧凑 = `capsuleHeight 62 + space3XL 24 = 86`）再加 `spaceL 12` 收底，末行完整可读。

| 读数（1440×900，逻辑像素） | 改前 | 改后 |
| --- | --- | --- |
| 抽屉内容区底边 | 876（= 900 − `space3XL`） | **802**（= 900 − 86 − 12） |
| 控制条胶囊上沿 | 814 | 814（不动） |
| 内容与胶囊间隙 | **−62（内容在胶囊下延伸整个胶囊高度）** | **+12** |

## 图

| 文件 | 场景 | 字节 |
| --- | --- | --- |
| `before-C-lib-squeeze-1440x900.png` | `D10-库C挤压`，底内距临时改回 `anchors.leftMargin` | 178,201 |
| `after-C-lib-squeeze-1440x900.png` | `D10-库C挤压`，本提交 | 160,737 |
| `after-C-lib-float-1440x900.png` | `D11-库C悬浮`，本提交 | 160,809 |

「改前」不是旧证据复用：两份产物是**同一份代码、同一套夹具、同一条命令**，只有抽屉底内距一行不同（改前那次临时把

```
anchors.bottomMargin: libraryPanel.drawerMode && libraryPanel.hasFile
                      ? libraryPanel.capsuleReserve + tokens.spaceL
                      : anchors.leftMargin
```

换回 `anchors.leftMargin`，重编、跑同两条场景、拍完立刻还原重编）。

## 命令

```
pwsh -NoProfile -File tools\qa\make_library_fixture.ps1          # qa\runtime\lib-40，40 条
pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Only 'D1[01]' ^
     -Exe build-693\Release\Palune.exe -OutDir qa\runtime\drawer2
```

`-Only '^D'` 全链 11 场景全 OK（D1 5.9s … D11 12.4s），无「未拿到截图」。

## 为什么要造数夹具

媒体库读的是真实扫描结果，不是演示数据。空库拍出来是一屏**居中空态**——书架根本没铺到底，"末尾被胶囊压住"这个问题在空库上不存在，改与不改长一个样（上一轮 `dock-modes-lib-2026-12-20/` 的 D10 就是这种图，当时因此把这条记成待办而没有取证）。

夹具用 40 个 **0 字节** `.mp4`：取证对象是排版不是缩略图，真实编码的 40 个文件要跑 40 次缩略图生成，9s 的抓图点等不完（扫描没结束 = 库里还是空的）；0 字节文件扫描瞬间完成，卡片落占位图，行高列宽与真实条目一致。条目数 40 在 76% 抽屉里排 6 列 × 2 行有余，第二行必然被内容区底边裁到。

改前那张图里“卡片底色一直延伸到 813（胶囊上沿 814）”就是被压住的证据：卡片不是在 802 结束，而是继续往胶囊底下钻，用户看不到它的下半截与文件名行。

## 判据与锁

1. 走查器 `D 队列` 链新增 `D11-库C悬浮`（10 → 11 场景），D10/D11 都带 `SeedLibrary = 'qa\runtime\lib-40'`、`PALUNE_SHOT_DELAY = 9000`。
2. 覆盖断言从「B/C 各一张挤压」升级为「B 一张挤压反证 + **C 挤压/悬浮成对**」：C 的两档不改抽屉宽度，差的就是这条底内距，只留一张时把它改成 0 也照样过。
3. 静态锁：`LibraryPanel.qml` 里必须出现 `capsuleBandAt`，谁把底内距写回常量或删掉，断言先红，不必等看图。

## 口径

- 胶囊**不藏**：控制条显隐只认静置计时（DESIGN-SYSTEM §13.6），一开抽屉就藏控制条会毁掉「鼠标一动就回来」的手感；本条只让内容让位。
- 让位是**常量**，不做「胶囊淡出后回收内距」：那会让列表在静置 2.5s 后整块下跳 98px。
- 没有文件在播时 C 根本不画胶囊（`LayoutC.capsule` 绑 `hasFile`），这时抽屉仍是普通 `space3XL` 收底，不留空带。