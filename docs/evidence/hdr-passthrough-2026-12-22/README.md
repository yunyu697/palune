# HDR 直通与峰值控制 · 取证（2026-12-22）

设置 → 播放页，HDR 段从「只有色调映射开关 + 固定目标峰值」扩到四项：

| 行 | 写什么 | mpv 属性 |
|---|---|---|
| HDR 色调映射（BT.2390） | 开＝`bt.2390`，关＝`auto` | `tone-mapping` |
| 映射目标峰值 | 600 / 800 / 1000 nits（夹到 200–2000） | `target-peak` |
| **HDR 直通**（新） | 开＝把 HDR 信号交给显示链 | `target-colorspace-hint` |
| **自动计算峰值**（新） | 开＝按画面实时亮度算峰值 | `hdr-compute-peak` |

## 图

| 文件 | 拍的是什么 |
|---|---|
| `after-hdr-default-dark.png` | 深色 + 两项默认关：两行开关都在「关」，右栏曲线正常亮度 |
| `after-hdr-default-light.png` | 浅色同上（外观档 = light，不跟随系统） |
| `after-hdr-passthrough-on.png` | 深色 + 直通与自动峰值都开：两枚开关点亮；右栏说明切成「HDR 直通已开启…这条曲线不参与」，EETF 曲线压到 45% 表示本栏当前不生效（不加新控件，只给视觉降级） |

三张都是 `1020×900`，设置页 PAGE=2（播放），滚动位 430，`PALUNE_SHOT_DELAY=7000`。

## 属性真的写进去了（不是「有入口」）

`PALUNE_PREFS_PROBE` 跑偏好探针，从 mpv 读回：

```
target-colorspace-hint = yes
hdr-compute-peak = yes
```

配置侧同样落盘（`settings.toml` 里是 `[playback] hdrPassthrough / hdrComputePeak`，应用启动重写配置时保留这两键）。`--m0-selftest` 与 `--p0-probe` 的 mpv 读回清单里也加了这两个名字，以后改坏了探针会直接报。

## 边界（写清楚，不当缺陷查）

- 显示器是否真的进 HDR，取决于显示链与显卡驱动；本项目只保证「把请求交给 mpv」，**点灯属真人验收**。
- 直通开启时色调映射曲线不参与，但 SDR 屏上 mpv 仍会按 `target-peak` 做映射——所以 hint 里写的是「不支持 HDR 时不生效」，不是「关掉映射」。
- 峰值自动计算与固定峰值同时只用一个：`hdr-compute-peak=yes` 时 `target-peak` 不参与，UI 用文案说明而不是把下拉置灰（置灰会让「当前值」失去可读性）。