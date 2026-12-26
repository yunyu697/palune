# ADR-0003 版本号语义与发布链顺序

- 状态：已采纳，含两次修正
- 上下文：出现过"改了 VERSION 但产物还是旧版本号"、"1.0.1 发不出去"。

## 决定

1. `VERSION` 是 **configure 期注入**（`CMakeLists.txt` 用 `file(STRINGS ...)`）。改版本号后**必须重新 configure**，再用 `--version` 确认；只跑 `cmake --build` 出来的还是旧号。
2. 版本语义放开为 `alpha|beta|RC|正式版`，正式版不限定 `1.0.0`，按阶段权重排序；`check_version.py` 与客户端 `src/update/Version.cpp` 必须同步。
3. 发布顺序固定：改版本 → 全量静态门禁 → 构建 → 单测 → 探针 → **CI 绿** → 打 tag → Release → 打包 → 独立验签 → 三方核对哈希 → 回填 RELEASES/notes/README。不许在 CI 红的时候打 tag，也不许重指 tag 掩盖问题。
4. 第三方 action 或镜像池抖动（Qt 下载失败、macOS runner 饥饿）只重跑同一 run（`gh run rerun`），不改代码、不重指 tag。

## 影响

- 用户侧一旦发过旧客户端，旧版只认旧版本号规则——升级路径要考虑"老客户端认不认新清单"。

## 依据

台账 DT-1037 / DT-1038（双主题验收只跑一次导致 B 皮肤关窗崩溃漏过）、HANDOFF（已移出仓库，索引见 `docs/HISTORY.md`）中发版顺序与外部抖动的记录。