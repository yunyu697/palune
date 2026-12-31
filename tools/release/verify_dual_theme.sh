#!/usr/bin/env bash
# 双主题起窗自检（macOS / Linux / AppImage）：同一个二进制按 theme A、theme C 各起一次窗，
# 每次都要满足三件事，缺一即失败：
#   1. 进程退出码为 0（退出码优先 —— 报告 PASS 但退出码非 0 一律判失败）；
#   2. 自检报告 verdict=PASS 且报告里的 theme 就是这一次钉死的主题；
#   3. 配置目录里没有崩溃记录（crashes/crash-*.json）。
#
# 由来的缺陷（2026-12-19，见台账 DT-1037）：B 布局在窗口销毁途中回调
# WindowController::setVideoInsets()，踩到半销毁的覆盖窗后 SIGABRT，退出码 3。
# 报告是在收尾之前写出的，所以「报告 PASS」完全掩盖了这个崩溃 —— 只看报告的门禁
# 抓不到它，历史上 Windows 验装一直只起 A 主题，mac/Linux 干脆没有起窗这一步。
#
# 注意 crashes/breadcrumbs.txt 是每次启动都会写的滚动痕迹（不是崩溃标记），
# 只有 crash-*.json 才代表真的崩过。
#
# 用法：bash tools/release/verify_dual_theme.sh <可执行文件> [输出目录]
#   可选环境变量：TIMEOUT（单次起窗秒数，默认 120）、QT_QPA_PLATFORM（默认 offscreen）
set -uo pipefail

BIN_ARG="${1:?用法: verify_dual_theme.sh <可执行文件> [输出目录]}"
OUT="${2:-qa/runtime}"
TIMEOUT="${TIMEOUT:-120}"

if [ ! -x "$BIN_ARG" ]; then
    echo "[FAIL] 不可执行：$BIN_ARG" >&2
    exit 1
fi
BIN="$(cd "$(dirname "$BIN_ARG")" && pwd)/$(basename "$BIN_ARG")"
mkdir -p "$OUT"
echo "被测二进制：$BIN"
echo "输出目录：$OUT"

# runner 上都装 python3；本机 Git Bash 里可能只有 python，而且 WindowsApps 下
# 的 python3 是应用商店占位程序（能解析到但跑不起来），所以逐个试到真能执行为止。
PYBIN=""
for cand in python3 python; do
    if command -v "$cand" >/dev/null 2>&1 && "$cand" -c 'print(1)' >/dev/null 2>&1; then
        PYBIN="$cand"
        break
    fi
done
if [ -z "$PYBIN" ]; then
    echo "[FAIL] 找不到可用的 python，无法校验自检报告" >&2
    exit 1
fi

# 不用 timeout(1)：macOS 默认没有 coreutils，GitHub 的 macOS runner 也没有 gtimeout。
run_with_timeout() {
    local secs="$1"
    shift
    "$@" &
    local pid=$!
    local waited=0
    while kill -0 "$pid" 2>/dev/null; do
        if [ "$waited" -ge "$secs" ]; then
            echo "  … ${secs}s 未退出，判定挂死，发 TERM/KILL"
            kill -TERM "$pid" 2>/dev/null || true
            sleep 3
            kill -KILL "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null
            return 124
        fi
        sleep 1
        waited=$((waited + 1))
    done
    wait "$pid"
    return $?
}

# 报告字段读不出来时打印空串，交给调用方判失败（不能当成功）。
read_report_field() {
    "$PYBIN" - "$1" "$2" <<'PY' 2>/dev/null
import json, sys
try:
    with open(sys.argv[1], encoding="utf-8") as fh:
        print(json.load(fh).get(sys.argv[2], ""))
except Exception:
    print("")
PY
}

failed=0
rows=""

for theme in A C; do
    low="$(printf '%s' "$theme" | tr 'A-Z' 'a-z')"
    cfg="$OUT/cfg-theme-$low"
    report="$OUT/launch-theme-$low.json"
    rm -rf "$cfg"
    mkdir -p "$cfg"
    printf '[ui]\ntheme = "%s"\n' "$theme" > "$cfg/settings.toml"
    rm -f "$report"

    echo "== 起窗：theme=$theme"
    export PALUNE_CONFIG_DIR="$cfg"
    export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"
    run_with_timeout "$TIMEOUT" "$BIN" --m2-config-check --report "$report"
    code=$?
    unset PALUNE_CONFIG_DIR

    verdict=""
    report_theme=""
    if [ -f "$report" ]; then
        verdict="$(read_report_field "$report" verdict)"
        report_theme="$(read_report_field "$report" theme)"
    fi
    crash_files="$(ls "$cfg"/crashes/crash-*.json 2>/dev/null | wc -l | tr -d ' ')"
    crash_files="${crash_files:-0}"

    ok=1
    reason=""
    if [ "$code" -ne 0 ]; then
        ok=0
        if [ "$verdict" = "PASS" ]; then
            # 这条就是本轮补的门禁：报告 PASS 不能抵退出码。
            echo "::error::theme=$theme 报告 verdict=PASS 但退出码 $code；退出码优先，判失败" >&2
            reason="退出码 $code（报告却 PASS）"
        else
            reason="退出码 $code"
        fi
    fi
    if [ -z "$verdict" ]; then
        ok=0
        reason="${reason:+$reason；}报告缺失或读不出 verdict"
    elif [ "$verdict" != "PASS" ]; then
        ok=0
        reason="${reason:+$reason；}报告 verdict=$verdict"
    fi
    if [ -n "$report_theme" ] && [ "$report_theme" != "$theme" ]; then
        ok=0
        reason="${reason:+$reason；}报告主题是 $report_theme，不是 $theme"
    fi
    if [ "$crash_files" != "0" ]; then
        ok=0
        reason="${reason:+$reason；}崩溃记录 crash-*.json=$crash_files 份"
    fi

    if [ "$ok" = "1" ]; then
        echo "   [OK] theme=$theme 退出码 0，verdict=PASS"
    else
        failed=1
        echo "[FAIL] theme=$theme：$reason" >&2
        echo "--- 日志末尾 40 行（$cfg/logs/palune.log） ---" >&2
        if [ -f "$cfg/logs/palune.log" ]; then
            tail -40 "$cfg/logs/palune.log" >&2 2>/dev/null || true
        else
            echo "（无日志）" >&2
        fi
        if [ -f "$cfg/crashes/breadcrumbs.txt" ]; then
            echo "--- 启动痕迹末尾 20 行 ---" >&2
            tail -20 "$cfg/crashes/breadcrumbs.txt" >&2 2>/dev/null || true
        fi
        ls "$cfg"/crashes/crash-*.json 2>/dev/null | sed 's/^/  崩溃记录：/' >&2 || true
    fi

    okjson=false
    [ "$ok" = "1" ] && okjson=true
    rows="${rows}${rows:+,}
    {\"theme\": \"$theme\", \"exitCode\": $code, \"verdict\": \"$verdict\", \"reportTheme\": \"$report_theme\", \"crashFiles\": $crash_files, \"ok\": $okjson}"
done

summary="$OUT/dual-theme.json"
overall=FAIL
[ "$failed" = "0" ] && overall=PASS
cat > "$summary" <<EOF
{
  "binary": "$BIN",
  "platform": "$(uname -s)",
  "timeoutSec": $TIMEOUT,
  "runs": [$rows
  ],
  "verdict": "$overall"
}
EOF
echo "--- $summary ---"
cat "$summary"

if [ "$failed" = "1" ]; then
    echo "[FAIL] 双主题起窗自检未通过" >&2
    exit 1
fi
echo "[OK] 双主题起窗自检通过"