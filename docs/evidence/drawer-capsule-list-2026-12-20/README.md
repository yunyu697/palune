# C 媒体库抽屉：列表视图也被胶囊压住（改前 / 改后）

1440×900 逻辑（2880×1800 px），主题 C，播放中（`Open` 带文件，所以胶囊在），媒体库抽屉打开，夹具 `qa\runtime\lib-40`（40 条同构条目）。

## 为什么还要拍一组

上一组 `drawer-capsule-2026-12-20/` 只拍了**海报墙**。媒体库有两种形态，`library.viewMode` 是持久化项——只拍海报墙，等于默认的列表视图一次都没被看过。而两种形态被压住时的观感不是一回事：

- 海报墙：最下面一排卡少了半张，卡片底被削掉。
- 列表：末行读不全，行底线被胶囊截断，**下一行的标题直接从胶囊底下透出来**（改前那张里「示例影片 10」就压在胶囊里的 `00:10` 时间码下面）。

## 结论

| 读数（逻辑 px） | 改前 | 改后（挤压） | 改后（悬浮） |
| --- | --- | --- | --- |
| 抽屉内容底边 | 872 | 801.5 | 801.5 |
| 控制条胶囊上沿 | 814 | 814 | 814 |
| 内容与胶囊的关系 | **重叠 58**（约 1.5 行） | 间隙 12.5 | 间隙 12.5 |

改后与海报墙同读数（内容底边 802 / 胶囊上沿 814 / 间隙 12），说明让位是几何级的，不因列表形态变化。挤压与悬浮两张同读数：C 的库两档不改面板几何，差的是队列那一侧。

## 图

| 文件 | 内容 |
| --- | --- |
| `before-C-lib-list-squeeze-1440x900.png` | 改前，挤压档 + 列表视图：第 10 行标题压在胶囊里 |
| `after-C-lib-list-squeeze-1440x900.png` | 改后，挤压档 + 列表视图：内容底边 801.5，间隙 12.5 |
| `after-C-lib-list-float-1440x900.png` | 改后，悬浮档 + 列表视图：同读数 |

## 怎么拍的

改前那张是**同一份代码**里临时把 `LibraryPanel.qml` 的抽屉底内距改回 `anchors.leftMargin`（即 `Tokens.capsuleBandAt` 之前的行为），重编、跑 `D12`、再还原重编——不是复用旧图。

```powershell
& pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Only 'D12' -Exe build-693\Release\Palune.exe -OutDir qa\runtime\listbefore
& pwsh -NoProfile -File tools\qa\run_experience_audit.ps1 -Only 'D1[23]' -Exe build-693\Release\Palune.exe -OutDir qa\runtime\list3
```

`D12/D13` 的 `SeedSettings` 是 `@{ 'ui.panelDock' = 'squeeze'|'float'; 'library.viewMode' = 'list' }`，`SeedLibrary` 指夹具目录（脚本按仓库根转绝对路径），`PALUNE_SHOT_DELAY=9000` 等缩略图/扫描落定。

## 判据与锁

- 走查器库覆盖块新增一条断言：主题 C 必须有「列表视图 + 挤压」「列表视图 + 悬浮」各一张，缺任一张直接判红（此前 D10/D11 存在、列表视图仍然可以零覆盖）。
- 原有静态锁保留：`qml/LibraryPanel.qml` 必须出现 `capsuleBandAt`。
- D 链现为 13 场景（D1–D13）。