# 控制条显隐：悬停常显 / 静置自动隐藏（2026-12-20）

这是**第一次**拍出「控制条自己隐藏」这一态。此前所有「播放中」的证据图都是常显版——不是规则没生效，而是抓图流程在抓之前会把控件强制打开（`AppController` 里那段 `setChromeVisible(true)`，修的是历史问题：播放中 2.5s 自动隐藏，第一版三主题证据全被拍空）。

## 两张图

| 文件 | 字节 | 环境 | 画面 |
| --- | --- | --- | --- |
| `after-A-chrome-pinned-1440x900.png` | 52,312 | `PALUNE_SHOT_CHROME=auto` + `PALUNE_SHOT_PIN=chrome-hover` | 标题条 + 控制条在，时间码 `00:10 / 00:20` |
| `after-A-chrome-idle-1440x900.png` | 15,222 | `PALUNE_SHOT_CHROME=auto`（不钉） | 整窗无控件，纯黑 |

同一命令、同一抓图点，只差一个环境变量。抓图点在**播放 10.1s 后**（日志：`START_FILE 20:06:37.511` → `真实窗口截图 20:06:47.604`），越过 2.5s 自动隐藏阈值 4 倍。

判据：

1. 钉住那张必须**有**控制条与时间码——证明「鼠标在热区时计时器不排期」。
2. 不钉那张必须**没有**控制条——证明隐藏真的会发生，而不是被常显强制盖住。
3. 两张的时间码/日志时间差要能对上 2.5s 阈值，避免「其实是暂停态」的误读（暂停态本就不隐藏）。

## 命令

```powershell
$env:PALUNE_CONFIG_DIR = 'qa\runtime\cfg-chrome-g'   # 隔离配置，settings.toml 写 language = "zh_CN"
$env:PALUNE_SHOT_SEED_QUEUE = 'qa\runtime\chrome-samples'   # 3 条 20s 彩色测试片
$env:PALUNE_SHOT_CHROME = 'auto'                     # 关掉抓图前的强制常显
$env:PALUNE_SHOT_PIN = 'chrome-hover'                # 钉「鼠标在热区」（不钉就删掉这行）

Palune.exe --ui-theme A `
  --ui-actions 'nextEpisode,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900,setWindowSize:1440x900' `
  --ui-capture "<绝对路径>.png"
```

`setWindowSize` 是**幂等空转**动作，重复调用没有副作用，只用来把抓图点往后推（每个动作 +1400ms）。7 个重复动作把抓图点从 4.2s 推到 13.8s，确保 mpv 起播延迟（本机 2–6s 不等）吃不完这段余量。

## 已知边界

- **画面区是黑的，正常。** `--ui-capture` 抓的是 Qt 壳层窗口；mpv 的画面画在独立的子窗上，不在这张图里。所以"播放中"的证据图一律没有画面内容，判据看控件与时间码，不看像素。
- **起播是异步且不稳定的。** 同一命令两次运行，`START_FILE` 可能相差几秒（18MB 的 60s 片甚至晚了 18s，抓出来是 `00:00 / 00:00` 的未起播态）。抓图点推得不够远就会被拍成"还没开始放"，看起来像"规则没生效"。
- **单文件队列时 `nextEpisode` 是空转。** 造数目录里只有一条片子时，`setUrls(urls,0)` 把索引停在 0，`nextEpisode` 没有下一条可去，于是既不起播也不报错——抓出来是空态首页。造数目录至少放两条。
- **真鼠标进不了这个窗。** CLI 没有鼠标注入；`SetCursorPos`/`EnumWindows` 在工具进程里拿不到 Palune 的窗口（不在同一交互桌面）。所以只能钉输入，不能钉指针。