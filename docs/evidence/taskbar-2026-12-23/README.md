# 设置窗进任务栏 / 任务视图（2.9.0，2026-12-23，本机 MS-7B54）

## 判据

Windows shell 决定一个顶层窗口进不进任务栏与 Alt-Tab / 任务视图，看的是三条：**可见**、**没有 owner**、**扩展样式里没有 `WS_EX_TOOLWINDOW`**。`WS_EX_APPWINDOW` 是保险丝——它与 `WS_EX_TOOLWINDOW` 同时存在时 Windows 按 `TOOLWINDOW` 处理，所以「只挂 APPWINDOW」不够，必须先把 `TOOLWINDOW` 摘掉。

2.9.0 之前 `SettingsWindow::showEvent` 主动挂 `WS_EX_TOOLWINDOW`（当时的意图是「设置窗只是主窗的附属，不要占任务栏」），结果主窗最大化挡住设置窗后，任务栏与任务视图里都没有可点的入口。

## 取证一：进程窗口样式枚举（`D:\palune-qa\taskbar29.ps1`，`--ui-panel settings` 起窗后 EnumWindows）

| hwnd | 标题 | visible | owner | exStyle | TOOLWINDOW | APPWINDOW |
|---|---|---|---|---|---|---|
| `0xe20a0` | `Palune 设置 - Palune` | true | `0x0` | `0x000c0000` | false | **true** |
| `0x131f44` | `Palune` | true | `0x0` | `0x000c0100` | false | true |
| `0x31201c` | `Palune Video Surface - Palune` | true | `0x0` | `0x08000080` | **true** | false |

`0x000c0000` = `WS_EX_APPWINDOW (0x40000)` | `WS_EX_LAYERED (0x80000)`；不含 `0x80`。视频窗仍是 `0x80`，行为不变。

## 取证二：自检探针（`--m0-selftest --report`，2.9.0 新增 altTab 段）

自检里先 `openSettingsWindow()` 再枚举——样式是在 `showEvent` 里改的，窗口不显示时量到的是创建时的默认值。

```json
"altTab": {
  "verdict": "PASS",
  "appWindowCount": 2,
  "settingsSeen": true,
  "settingsIsAppWindow": true,
  "settingsOwnerless": true,
  "videoIsToolWindow": true,
  "overlayIsAppWindow": true,
  "windows": [
    {"title": "Palune 设置 - Palune", "appWindow": true, "toolWindow": false, "ownerless": true},
    {"title": "Palune — lavfi:testsrc=size=1280x720:rate=30", "appWindow": true, "toolWindow": false, "ownerless": true},
    {"title": "Palune Video Surface - Palune", "appWindow": false, "toolWindow": true, "ownerless": true}
  ]
}
```

`appWindowCount` 从 1 改成 2 是本版的有意变更：主窗 + 设置窗各一条，视频窗仍不进这两个列表。

## 没取到的证据

本机取证时桌面处于锁屏态，`SendInput` 发的 Alt+Tab 落在锁屏上，截屏只能拍到锁屏壁纸——**没有 Alt-Tab 切换器的实拍图**，不予采用。任务栏 / 任务视图的可见性以窗口样式位与自检探针为准。