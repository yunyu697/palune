# 挤压档扩到 B / C：队列三主题两档取证（2026-12-20）

设置 `[ui] panelDock` 的两种让位方式在 **B / C** 两侧皮肤上的原始读数。A 主题的两档读数在
`docs/evidence/dock-modes-2026-12-20/`（那份是媒体库为主）。本次改动的缺陷与口径见
`docs/DESIGN-SYSTEM.md` §11.1f。

## 改前缺陷

让位判定有两份：主窗按「队列打开 + squeeze」就给画面下发右侧内缩，而队列面板自己多一道
`themeId === "A"`。于是 B/C 上选了挤压、开队列时**画面缩了 360、面板还是浮窗**，右缘留一条空带
（1.0.1 记过同类空带）。B 还有第二写者：`LayoutB.qml` 自己按检查器宽度写 `setVideoInsets`，与主窗互抢。

改后判定只有一份：`qml/components/Dock.js` 的 `squeezePanel()` / `columnWidth()` / `chromeReserve()`。

## 取证命令

```powershell
pwsh -NoProfile -File "tools\qa\run_experience_audit.ps1" -Only '^D' `
  -Exe "build-693\Release\Palune.exe" -OutDir "qa\runtime\dock-full"
```

四个场景都带 `Open=$sampleLong`（`21-h264-480p-long60s.mp4`）与 `SeedQueue=qa\runtime\wide-queue`：
不打开文件时 C 的胶囊在空态根本不出现，拍出来只是「黑画面 + 一列面板」，看不到胶囊是否让位。
窗口一律 1440×900，抓图 DPR 2（PNG 2880×1800）。

| 场景 | 主题 | 档位 | 文件 | 字节 |
| --- | --- | --- | --- | --- |
| D3 | B | squeeze | `after-B-queue-squeeze-1440x900.png` | 111,741 |
| D4 | B | float | `after-B-queue-float-1440x900.png` | 114,598 |
| D5 | C | squeeze | `after-C-queue-squeeze-1440x900.png` | 125,574 |
| D6 | C | float | `after-C-queue-float-1440x900.png` | 127,451 |

## 逐像素读数（逻辑像素，窗口 1440×900）

列宽 360（`queueDockWidthAt`），列与画面之间一道 `spaceM` = 8，故 `chromeReserve` = 368。

| 读数 | B squeeze (D3) | B float (D4) | C squeeze (D5) | C float (D6) |
| --- | --- | --- | --- | --- |
| 顶栏玻璃右缘 | 1072 | 1440（满宽） | —（C 无顶栏） | — |
| 控制条 / 胶囊右缘 | 1072 | 1432 | 1014 | 1432 |
| 右上窗控最右（× 圆右缘） | 1054 | 1424 | 1054 | 1424 |
| 列体范围 | 1080–1440 | 无（浮窗 1080–1424） | 1080–1440 | 无（浮窗 1080–1424） |
| 胶囊水平中心 | — | — | 536（= 1072/2） | 720（= 1440/2） |

结论：挤压档下 `1440 − 368 = 1072` 是三主题共用的「画面右缘」，顶栏、控制条、胶囊、窗控都停在它左侧；
窗控再让 `spaceL`（× 圆右缘 1054）。C 的胶囊宽度不变（两档都是 956），只整体左移半个列宽，
仍居中于画面而不是居中于窗口——否则胶囊右端会钻到列底下。

## 复核方式（可重跑）

```powershell
# 取某一行做亮度游程，看右缘落在哪个逻辑像素
Add-Type -AssemblyName System.Drawing
$b=[System.Drawing.Bitmap]::new("docs\evidence\dock-modes-bc-2026-12-20\after-B-queue-squeeze-1440x900.png")
foreach($x in @(2120,2140,2150,2160,2200)){ $c=$b.GetPixel($x,40); "x$([math]::Round($x/2)) = $($c.R),$($c.G),$($c.B)" }
```

判读口径：顶栏玻璃 `13,14,18`，窗控底衬 `6,6,8`，列描边 `51,54,59`，列体 `15,19,25`，画面黑 `0,0,0`。
**不要**用「目视缩略图」定左右缘——本轮先按缩略图误判成「顶栏只到 949」，逐像素才发现 949 是窗控底衬
开始变暗的位置，真实右缘是 1072。
## 顺带修掉的一个走查器假红

整链跑 `-Only '^D'` 时曾出现「前面几个场景 OK、后面连续 4 个未拿到截图」，耗时都正好撞 20s 上限、
`stderr` 全空、进程仍活着；单独只跑后 4 个则全绿，说明不是被测改动坏了。原因是每个场景开头
`Stop-Process` 之后只 `Start-Sleep 400ms` 就起下一个实例：被杀的那只还没退干净，新实例抢到同名互斥
后不再开窗，抓图点永远等不到。现在改成「杀完轮询到同名进程真的消失（上限 8s）再起下一个」，
整链重跑 6/6 全绿。