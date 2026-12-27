# QML 静态门禁：用 qmllint 扫全部界面文件，只对“结构性错误”失败。
# 背景：qml/SettingsPanel.qml 曾把 font.family 写在 Rectangle 上，编译能过，
# 但运行到创建窗口时整个 Main.qml 起不来——这类错误必须在出包前拦住。
# “unqualified” 等风格类警告不计入，避免把现有代码一次性全部染红。
param(
    [string]$QmlDir = "qml",
    [string]$OutFile = "",
    [string]$Qmllint = "",
    # 只跑脚本自带的三条判据、不调 qmllint。给会红自证用：
    # 低版本 qmllint 不报的写法，必须能单独证明本脚本自己拦得住。
    [switch]$SkipLint,
    # 明确允许低版本 qmllint 放行（默认不允许：版本不同就等于换了判据，绿了也不算数）。
    [switch]$AllowOlderQmllint
)

$ErrorActionPreference = "Stop"

if (-not $SkipLint) {
    if (-not $Qmllint) {
        $cmd = Get-Command qmllint -ErrorAction SilentlyContinue
        if ($cmd) {
            $Qmllint = $cmd.Source
        }
    }
    if (-not $Qmllint -or -not (Test-Path $Qmllint)) {
        $candidates = @(
            $env:PALUNE_QML_LINT,
            "C:\Qt\6.9.3\msvc2022_64\bin\qmllint.exe",
            # 只装 qmllint 的最小运行时（qtbase + qtdeclarative 解包，约 1.7 GB）
            "C:\Qt\qmllint-6.9.3\bin\qmllint.exe",
            "C:\Qt\6.8.3\msvc2022_64\bin\qmllint.exe"
        )
        if ($env:QT_ROOT) { $candidates += (Join-Path $env:QT_ROOT "bin\qmllint.exe") }
        $Qmllint = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    }
    if (-not $Qmllint) {
        throw "找不到 qmllint；请把 Qt 的 bin 目录加入 PATH 或用 -Qmllint 指定"
    }
}

$files = @(Get-ChildItem -Path $QmlDir -Recurse -Filter *.qml -File | ForEach-Object { $_.FullName })
if ($files.Count -eq 0) { throw "在 $QmlDir 下没有找到 QML 文件" }

# 版本必须打出来：CI 是 Qt 6.9.3，本机若还是 6.8.3，结论不能直接当放行依据（见 DT-1002）。
# 调用一律走 Start-Process + 重定向：直接 `& qmllint` 在某些会话里会挂住（控制台附着问题），
# 表现为进程 CPU 为 0、窗口标题 qmllint、永不返回，一挂就是几十分钟。
# 路径必须自己加引号：-ArgumentList 不做转义，仓库路径含空格（…\Tyler Zhang\…）时
# qmllint 收到的是被空格切碎的碎片，一个文件都没扫、却照样 exit 0——本地全绿、CI 红，
# 白烧一轮 4.5.0（印证见 D:\palune-qa\ufa\probe_arglist_space.py：不加引号输出 0 行，加引号 217 行）。
$stdoutTmp = Join-Path ([IO.Path]::GetTempPath()) ("palune-qmllint-out-{0}.txt" -f $PID)
$stderrTmp = Join-Path ([IO.Path]::GetTempPath()) ("palune-qmllint-err-{0}.txt" -f $PID)

function Invoke-Qmllint {
    param([string[]]$Arguments)
    $proc = Start-Process -FilePath $Qmllint -ArgumentList $Arguments -NoNewWindow -PassThru `
        -RedirectStandardOutput $stdoutTmp -RedirectStandardError $stderrTmp
    if (-not $proc.WaitForExit(600000)) {
        $proc.Kill()
        throw "qmllint 超时（600 s）：$Qmllint"
    }
    $out = @()
    foreach ($f in @($stdoutTmp, $stderrTmp)) {
        if (Test-Path $f) { $out += [IO.File]::ReadAllLines($f) }
    }
    Remove-TempFiles
    return , $out
}

function Remove-TempFiles {
    foreach ($f in @($stdoutTmp, $stderrTmp)) {
        if (Test-Path $f) { [IO.File]::Delete($f) }
    }
}

if (-not $SkipLint) {
    $lintVersion = (Invoke-Qmllint -Arguments @('--version') | Select-Object -First 1)
    Write-Output "qmllint: $lintVersion ($Qmllint)"
    # 版本不同 = 判据不同。DT-1002 的教训就是本地 6.8 全绿、CI 6.9 红，白烧一轮发版；
    # 所以这里不再只打印提示，而是直接判红，要放行必须显式 -AllowOlderQmllint。
    if ($lintVersion -notmatch '6\.(9|1\d)') {
        if (-not $AllowOlderQmllint) {
            Write-Output "qmllint 版本 $lintVersion 与 CI（6.9.x）不同口径：不算放行依据。"
            Write-Output "要按本机旧版本出结论，请显式加 -AllowOlderQmllint（结论不能当 CI 绿）。"
            exit 5
        }
        Write-Output "注意：已按 -AllowOlderQmllint 在旧版本 qmllint 下出结论，`.item` 判据由本脚本自带规则兜底"
    }

    $quoted = @($files | ForEach-Object { '"' + $_ + '"' })
    $output = @(Invoke-Qmllint -Arguments $quoted)
    if ($OutFile) {
        $parent = Split-Path -Parent $OutFile
        if ($parent -and -not (Test-Path $parent)) {
            New-Item -ItemType Directory -Force -Path $parent | Out-Null
        }
        $output | Set-Content -Path $OutFile -Encoding UTF8
    }

    # 先证明「真的扫了」：输出里必须能数出被扫过的 .qml 文件。
    # 路径带空格被切碎时 qmllint 一个文件都没扫，却照样 exit 0，这条就是拦那种假绿。
    $scanned = @()
    foreach ($line in $output) {
        foreach ($m in [regex]::Matches([string]$line, '([^\\/]+\.qml):\d+:\d+')) {
            $scanned += $m.Groups[1].Value
        }
    }
    $scanned = @($scanned | Sort-Object -Unique)
    Write-Output "qmllint 输出涉及 $($scanned.Count) / $($files.Count) 个文件（其余无告警）"
    if ($scanned.Count -eq 0) {
        Write-Output "qmllint 没有扫到任何文件（输出无 文件:行:列）：判据未生效，不能当绿。"
        Write-Output "常见原因：路径含空格导致参数被切碎，或 qmllint 参数写法变了。"
        exit 6
    }

    $pattern = '\[(missing-property|unresolved-type|syntax|compiler)\]'
    $problems = @($output | Select-String -Pattern $pattern)
    if ($problems.Count -gt 0) {
        $problems | ForEach-Object { Write-Output $_.Line }
        Write-Output "qmllint：$($files.Count) 个文件，发现 $($problems.Count) 条结构性错误"
        exit 2
    }
}

# 第二条判据，不依赖 qmllint 版本：跨 Loader 的成员访问必须显式转换类型。
# 背景（DT-1002）：`libraryLoader.item.episodeSequence()` 的静态类型是 QObject，
# Qt 6.9 的 qmllint 判 missing-property，6.8 不判；同一份代码两套结论，
# 结果本地全绿、CI 红，一次发版白烧两轮。这里在本地就把它按 `.item.xxx` 抓出来。
$itemHits = @()
foreach ($f in $files) {
    $lineNo = 0
    foreach ($line in [IO.File]::ReadAllLines($f)) {
        $lineNo++
        if ($line -match '\.item\.[A-Za-z_]' -or $line -match '=\s*[A-Za-z_][\w.]*\.item\s*$') {
            $itemHits += "$(Split-Path $f -Leaf):$($lineNo) $($line.Trim())"
        }
    }
}
if ($itemHits.Count -gt 0) {
    $itemHits | ForEach-Object { Write-Output $_ }
    Write-Output "Loader.item 直接取成员：$($itemHits.Count) 处未做类型转换（改成 `.item as <类型>` 再取）"
    exit 3
}

# 第三条判据：Qt.application.font 在 Qt 6 不存在。
# 背景（4.1.0）：Canvas 里拼 ctx.font 时写了 `Qt.application.font.family`，
# 本机 qmllint 不报，CI 的 Windows job 判 missing-property（结构性错误），一次发版白跑一轮。
# 族名改取隐藏 Text 的 font.family（继承父链字体，与界面一致）。
$appFontHits = @()
foreach ($f in $files) {
    $lineNo = 0
    foreach ($line in [IO.File]::ReadAllLines($f)) {
        $lineNo++
        # 只看代码部分：注释里提到这个写法（说明为什么禁用）不算违规。
        $code = ($line -replace '//.*$', '')
        if ($code -match 'Qt\.application\.font') {
            $appFontHits += "$(Split-Path $f -Leaf):$($lineNo) $($line.Trim())"
        }
    }
}
if ($appFontHits.Count -gt 0) {
    $appFontHits | ForEach-Object { Write-Output $_ }
    Write-Output "Qt.application.font：$($appFontHits.Count) 处（Qt 6 无此成员，改用隐藏 Text 的 font.family）"
    exit 4
}

if ($SkipLint) {
    Write-Output "自带规则：$($files.Count) 个文件，三条判据均未命中（本次未经 qmllint）"
} else {
    Write-Output "qmllint：$($files.Count) 个文件，未发现结构性错误（Loader.item 成员访问均已显式转换）"
}
exit 0
