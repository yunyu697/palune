# 更新通道离线演练（2026-12-16，无实机条件）

## 为什么做

1.0.0 一旦发布就会接管 `releases/latest`，客户端的「检查更新」从此指向正式版清单——这一步发出去收不回。但没有 NAS、没有 Plex、没有第二台机器，也没法装包点界面。于是改用客户端自带的 headless 入口在**这台机器内部**把更新链路跑通：

```
Palune.exe --update-check --update-url http://127.0.0.1:8766/latest.json --report <json> --download-dir <dir>
```

清单由仓库自带 `tools/release/gen_manifest.py` 用测试私钥（`tools/update/test-key.pem`）签发；`resources/trust/update.pub` 与 `resources/trust/test-update.pub` 内容一致（都是测试公钥），所以客户端直接能验签。构建用重新 configure 过的 `1.0.0-RC5`（`--version` 已确认）。

## 结果（五场景）

| 场景 | 清单版本 | 客户端判定 | 结论 |
|---|---|---|---|
| S1 新版本 | `1.0.0` | `available`，`availableVersion=1.0.0` | ✅ 正式版清单能被 RC5 正确识别，签名校验通过 |
| S2 补丁版 | `1.0.1` | `error` / `UPD-003`：仅正式版 1.0.0 可以不带 alpha 后缀 | ❌ **客户端拒绝任何非 1.0.0 的正式版本** |
| S3 旧版本 | `0.9.9` | `error` / `UPD-003`（同上） | ❌ 连降级版本都解析不了 |
| S4 线上真实 RC5 清单 | `1.0.0-RC5` | `error` / `UPD-003`：版本号格式不合法，应为 `MAJOR.MINOR.PATCH-alphaN` | ❌ RC 清单客户端完全解析不了 |
| S5 签名被篡改 | `1.0.0`（签名改 4 位） | `error` / `UPD-004`：签名校验失败，已拒绝使用 | ✅ 验签是硬门禁，篡改被挡 |

`currentVersion` 五个场景均为 `1.0.0-RC5`（重新 configure 后正确）。

## 两个必须知道的结论

1. **1.0.0 本身可以正常发**：RC5 客户端能识别 `1.0.0` 清单，版本比较、签名、下载地址解析都通。正式版发布这一步没有阻塞。
2. **但发完就"锁死"在 1.0.0**：`src/update/Version.cpp` 的正则只允许 `MAJOR.MINOR.PATCH[-alphaN]`，且额外加了一条硬规则——不带后缀时**必须是 `1.0.0`**。这意味着 1.0.0 之后任何 `1.0.1` / `1.1.0` 的更新清单，都会被所有已安装客户端判为"版本号不合规"并拒绝。**补丁版计划在当前客户端上不成立。**

## 附带发现（操作层面）

`VERSION` 是在 **cmake configure 阶段**读进构建的（`CMakeLists.txt` 第 6 行 `file(STRINGS ...)`）。只跑 `cmake --build` 不会刷新版本号——本次演练第一次跑出来的 `currentVersion` 就是 `1.0.0-RC4`，重新 `cmake -S . -B build` 之后才是 `1.0.0-RC5`。发版当天若按增量构建打包，包内版本号会是上一版。

## 修复后复验（同日 05:0x，`src/update/Version.cpp` 已扩解析器）

根因确认：`Version.cpp` 的正则只写到 `-alphaN`，`validateVersionRule()` 里还硬挂着「不带后缀必须等于 `1.0.0`」——这是 M0 落地时写的开发期规则（唯一一次提交 `4a28649`），不是产品决策。已改为支持 `alpha|beta|RC`、正式版不限定 `1.0.0`、版本序按 alpha < beta < RC < 正式版比较；同步去掉 `tools/version/check_version.py` 里同样的限制。

复验结果（同一台机器、同一个 `--update-check` 通道，`tools/qa/update_drill.py` 一键跑）：

| 清单版本 | 修复前 | 修复后 |
|---|---|---|
| `1.0.0` | `available` | `available` |
| `1.0.1` | `UPD-003` 拒绝 | **`available`** |
| `1.1.0` | 未测 | **`available`** |
| `0.9.9` | `UPD-003` 拒绝 | **`uptodate`**（正确判为无更新） |
| `1.0.0-RC6` | `UPD-003` 拒绝 | **`available`** |
| `1.0.0-RC5`（与当前同号） | `UPD-003` 拒绝 | **`uptodate`** |
| 篡改签名 | `UPD-004` | `UPD-004`（门禁未削弱） |

单元测试同步重写：`tst_version` 现覆盖正式补丁版/次版本、`-RCn`（含小写 `rc`）、阶段排序 `alpha1 < alpha10 < beta1 < RC1 < RC11 < 1.0.0 < 1.0.1`、裸后缀与非法输入拒绝。9 个用例全绿。

原始 report 在 `after-fix/`，汇总 `after-fix/drill-result.json`。

## 证据文件

- `report-S1.json` … `report-S5.json`：客户端写出的原始 report
- `latest-1.0.0.json` / `latest-1.0.1.json` / `latest-0.9.9.json` / `latest-tampered.json`：本地签发与篡改的清单
- `latest-rc5-real.json`：从 Release `1.0.0-RC5` 下载的真实 `latest.json`

复跑方式见 `docs/runbook-1.0.0.md` §7「离线更新演练」。