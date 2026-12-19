# 系统媒体控制：三平台探针证据（2026-12-19）

1.4.0 把「系统媒体控制」从 Windows 单平台扩到三平台。本目录是 `--media-controls-probe` 的原始报告，
一份一份对应真实运行，不做二次加工。

| 文件 | 平台 | 后端 | 断言 | 来源 |
| --- | --- | --- | --- | --- |
| `probe-windows.json` | Windows 11（MS-7B54 实机） | `win-smtc` | 15/15 true | 本机构建产物 `build-693\Release\Palune.exe`，样本 `qa/runtime/samples/21-h264-480p-long60s.mp4` |
| `probe-macos-ci.json` | macOS（GitHub Actions runner） | `mac-nowplaying` | 15/15 true | CI run `50513550939`，artifact `media-controls-probe-macOS` |
| `probe-linux-ci.json` | Ubuntu 26.04（GitHub Actions runner，`dbus-run-session`） | `linux-mpris` | 16/16 true | CI run `50513550939`，artifact `media-controls-probe-Linux` |

三平台同一份断言（Linux 多一条 `systemChannelPlayPauseReachesPlayer`，因为只有它有可注入的系统通道）：

- `sessionCreated` / `idleHasNoTitle`：会话建起来，没播时不写假标题。
- `titleWritten` / `statePausedWritten` / `timelineWritten`：片名、暂停态、时长真的写进去。
- `systemSeesSession` / `systemTitleMatches` / `systemStatePaused` / `systemTimelineVisible`：
  **从系统侧读回**同一份数据（Windows = `GlobalSystemMediaTransportControlsSessionManager`，
  macOS = `MPNowPlayingInfoCenter.nowPlayingInfo`，Linux = 另一条 D-Bus 连接的 `Properties.GetAll`）。
- `playButtonResumes` / `pauseButtonPauses` / `systemStatePlaying`：按钮走与应用内一致的内部路径，播放器与系统侧一起翻转。
- `seekApplies`：拖进度真落到目标位置（`target>1s` 才算数，拿不到时长时判红而不是假通过）。
- `disableDropsSystemSession` / `reenableRestoresSystemSession`：关开关后系统侧会话消失，重开恢复。

## 边界（不要当成已验证）

- **硬件媒体键投递没验**：探针只到「按钮 → 应用内动作」这一段。键盘/耳机上的媒体键是否真投到本进程，属 `docs/manual-acceptance.md` §4 的真人项，本轮按用户要求继续搁置。
- **macOS 系统面板外观没验**：`nowPlayingInfo`/`playbackState` 写得对，不等于控制中心那张卡片的排版符合预期；runner 是 headless，看不到 UI。
- **Linux 桌面面板没验**：MPRIS 属性齐全、`playerctl` 类客户端能读能控，但 GNOME/KDE 面板实际渲染未截图。
- **CI 上的时长靠 null 输出**：runner 无声卡无 GPU，mpv 默认 `ao`/`vo` 初始化失败会把文件整体中止（时长恒 0）。探针步骤设 `PALUNE_MPV_AO=null`、`PALUNE_MPV_VO=null`，只让输出走 null，解码与时间轴照常；真实桌面上不存在这个前提。

## 复现

```bash
# Windows（本机）
build-693\Release\Palune.exe --media-controls-probe \
  --video qa\runtime\samples\21-h264-480p-long60s.mp4 \
  --report qa\runtime\media-controls-probe.json

# Linux（需要 session bus）
dbus-run-session -- <bin>/Palune --media-controls-probe \
  --video qa/runtime/samples/21-h264-480p-long60s.mp4 \
  --report qa/runtime/media-controls-probe.json
```

旧名 `--smtc-probe` 仍是别名；报告里的 `backend` 字段用于区分三平台（`win-smtc` / `mac-nowplaying` / `linux-mpris`）。
Linux 报告还带 `diagnostics`（总线 introspection 里真实存在的接口）与 `systemChannel`（第二条 D-Bus 连接发一次 PlayPause 的结果），
这两个字段是在「adaptor 接口没导出」那次踩坑后加的。