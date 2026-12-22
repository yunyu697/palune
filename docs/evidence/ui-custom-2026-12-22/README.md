# 2.1.0 界面自定义档位证据

版本 `2.1.0`，本机构建 `build-693\Release\Palune.exe`（Qt 6.9.3 MSVC Release）。

| 文件 | 尺寸 | 拍的档位 |
| --- | --- | --- |
| `ui-custom-large-1020x900.png` | 1020×900 | 大 / 精简 / 常显 / 宽 |
| `ui-custom-small-1020x900.png` | 1020×900 | 小 / 无动效 / 10 秒 / 窄 |
| `ui-custom-large-560x760.png` | 560×760 | 大 / 精简 / 常显 / 宽（窄窗，验证大档不换行、不裁切） |
| `queue-wide-1440x900.png` | 1440×900 | 播放队列宽档（420，1440 窗内未被夹取） |
| `queue-narrow-1440x900.png` | 1440×900 | 播放队列窄档（300） |

## 复现

配置目录是隔离的临时目录，`settings.toml` 只有 `[ui]` 段 + 四个键（`theme = "A"`）；
档位只写名字，像素在 `Tokens.qml` 派生。

```
$env:PALUNE_CONFIG_DIR   = <隔离目录>            # 内含 settings.toml
$env:PALUNE_SETTINGS_PAGE = "0"                  # 通用页
$env:PALUNE_SHOT_DELAY    = "4000"
$env:PALUNE_SHOT_SETTINGS_SCROLL_AFTER = "275"   # 1020×900；560×760 取 300
Palune.exe --ui-panel settings --ui-capture <abs.png> --ui-size 1020x900
```

队列两张不需要滚动：`--open <样片> --ui-actions "openQueue" --ui-capture <abs.png> --ui-size 1440x900`。

两条硬注意事项：

1. PNG 在进程退出后数秒才落盘（先 0 B 再写），要轮询 `Length -gt 10000`，别按「进程退出即有文件」判断。
2. 残留 `Palune` 进程会占单实例锁，后续启动 0.3s 静默 `exit=0` 且不出图；每次拍前先杀干净。