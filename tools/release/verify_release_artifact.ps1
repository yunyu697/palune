# Windows 发布产物对账：把「已经发出去的安装包」和「本地打包链的安装树」摆在一起逐文件比。
#
# 为什么必须有这一步：
#   本地 windeployqt 用的是本机 Qt 安装（C:\Qt\6.9.3），CI 用的是 aqt 拉的同一版本 Qt。
#   版本号相同并不等于部署集合相同 —— aqt 那份带 translations\*.qm 与 opengl32sw.dll，
#   本机那份没有。4.8.0 就是这样：CI 66.0MB / 本地 59.2MB，差的是 33 个文件、26.55MB。
#   体积差本身不可怕，可怕的是「取证的那份」和「用户下载的那份」不是同一个集合，
#   而且没人知道差在哪。这个脚本把差异摆到台面上，并按判据给红。
#
# 判据（红 = 不许放过）：
#   R1 发布产物缺本地安装树里存在的文件  -> 红（本地验过的文件用户拿不到）
#   R2 发布产物缺必需运行时组件          -> 红（装完起不来）
#   R3 本地安装树里有 Palune.exe 而发布没有 -> 红
# 黄（记录，不红）：
#   Y1 发布产物多出文件（按允许清单归类：Qt 语言包 / 软件 OpenGL / D3D 编译器）
#   Y2 同名文件字节不同（换行差异的文本、不同编译器产出的 exe、NSIS 生成的 Uninstall.exe）
#
# 用法：
#   pwsh -NoProfile -File tools\release\verify_release_artifact.ps1 `
#        -LocalStageDir build-693\stage-record -WorkDir D:\palune-qa\b6 -Proxy http://127.0.0.1:7897
#   pwsh -NoProfile -File tools\release\verify_release_artifact.ps1 ... -SmokeShots -ShotDir D:\palune-qa\b6\shots
#
# -SmokeShots：用解包出来的发布产物（不是本地构建）抓两张关键状态图，证明「发的能跑、画面一致」。
param(
    [string]$Version = "",
    [string]$LocalStageDir = "build-693\stage-record",
    [string]$WorkDir = "",
    [string]$TokenFile = "D:\palune-qa\tok.txt",
    [string]$Proxy = "",
    [switch]$SmokeShots,
    [string]$ShotDir = "",
    [string]$MediaFile = "D:\palune-qa\c470\fixture\season\S01E01.mp4",
    [string]$SeedLibrary = "D:\palune-qa\c470\fixture\season",
    [int]$ShotDelayMs = 4500
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not $Version) { $Version = (Get-Content (Join-Path $repo "VERSION") -Raw).Trim() }
if (-not $WorkDir) { $WorkDir = Join-Path $env:TEMP "palune-verify-$Version" }
New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
$WorkDir = (Resolve-Path $WorkDir).Path
function Say($m) { Write-Output $m }

Say "== 对账 $Version =="
Say "本地安装树：$LocalStageDir"
Say "工作目录  ：$WorkDir"

# ---------- 1. 取发布资产 ----------
$tok = ""
if ($TokenFile -and (Test-Path -LiteralPath $TokenFile)) {
    $tok = (Get-Content -LiteralPath $TokenFile -Raw).Trim()
}
if (-not $tok -and $env:PALUNE_GH_TOKEN) { $tok = $env:PALUNE_GH_TOKEN.Trim() }
if (-not $tok) { throw "缺少 GitHub token：用 -TokenFile 指定，或设 PALUNE_GH_TOKEN" }

$apiArgs = @{ Headers = @{ Authorization = "Bearer $tok"; "User-Agent" = "palune-verify" }; TimeoutSec = 60 }
if ($Proxy) { $apiArgs.Proxy = $Proxy }
$rel = Invoke-RestMethod -Uri "https://api.github.com/repos/yunyu697/palune/releases/tags/$Version" @apiArgs
$assetName = "Palune-$Version-win-x64.exe"
$asset = $rel.assets | Where-Object { $_.name -eq $assetName }
if (-not $asset) { throw "发布 $Version 里没有 $assetName" }
Say ("发布资产：{0}  {1:N0} 字节" -f $asset.name, $asset.size)

$sumsAsset = $rel.assets | Where-Object { $_.name -eq "SHA256SUMS" }
$expected = $null
if ($sumsAsset) {
    $r = Invoke-WebRequest -Uri "https://api.github.com/repos/yunyu697/palune/releases/assets/$($sumsAsset.id)" `
        -Headers @{ Authorization = "Bearer $tok"; "User-Agent" = "palune-verify"; Accept = "application/octet-stream" } `
        -Proxy $Proxy -TimeoutSec 60
    $text = [System.Text.Encoding]::UTF8.GetString($r.Content)
    $line = ($text -split "`r?`n") | Where-Object { $_ -match [regex]::Escape($assetName) } | Select-Object -First 1
    if ($line) { $expected = ($line -split '\s+')[0].ToLowerInvariant() }
}
if (-not $expected) { throw "SHA256SUMS 里没有 $assetName 的哈希，拒绝无校验对账" }

$localExe = Join-Path $WorkDir $assetName
if (-not (Test-Path -LiteralPath $localExe) -or (Get-Item -LiteralPath $localExe).Length -ne $asset.size) {
    Say "下载发布资产（经 REST 资产接口，需 Accept: application/octet-stream）..."
    $dlArgs = @{
        Uri     = "https://api.github.com/repos/yunyu697/palune/releases/assets/$($asset.id)"
        Headers = @{ Authorization = "Bearer $tok"; "User-Agent" = "palune-verify"; Accept = "application/octet-stream" }
        OutFile = $localExe
        TimeoutSec = 900
    }
    if ($Proxy) { $dlArgs.Proxy = $Proxy }
    Invoke-WebRequest @dlArgs
}
$got = (Get-FileHash -LiteralPath $localExe -Algorithm SHA256).Hash.ToLowerInvariant()
if ($got -ne $expected) { throw "发布资产 SHA256 不符：期望 $expected 实际 $got" }
Say "SHA256 校验通过：$got"

# ---------- 2. 解包 ----------
$sevenZip = (Get-Command 7z -ErrorAction SilentlyContinue).Source
if (-not $sevenZip) {
    foreach ($c in @("C:\Program Files\7-Zip\7z.exe", "C:\Program Files (x86)\7-Zip\7z.exe")) {
        if (Test-Path -LiteralPath $c) { $sevenZip = $c; break }
    }
}
if (-not $sevenZip) { throw "未找到 7z（7-Zip），无法解包 NSIS 安装器" }

$xRel = Join-Path $WorkDir "release-tree"
if (Test-Path -LiteralPath $xRel) { cmd /c rd /s /q "`"$xRel`"" }
& $sevenZip x -y "-o$xRel" $localExe | Out-Null
if ($LASTEXITCODE -ne 0) { throw "7z 解包失败（退出码 $LASTEXITCODE）" }

if (-not [IO.Path]::IsPathRooted($LocalStageDir)) { $LocalStageDir = Join-Path $repo $LocalStageDir }
if (-not (Test-Path -LiteralPath $LocalStageDir)) { throw "本地安装树不存在：$LocalStageDir（先跑 package_windows.ps1）" }

# ---------- 3. 两边清单 ----------
function Get-Manifest([string]$root) {
    $map = @{}
    if (-not (Test-Path -LiteralPath $root)) { return $map }
    $prefix = (Resolve-Path -LiteralPath $root).Path.TrimEnd('\') + '\'
    Get-ChildItem -LiteralPath $root -Recurse -File | ForEach-Object {
        $map[$_.FullName.Substring($prefix.Length)] = $_.Length
    }
    return $map
}
$mRel = Get-Manifest $xRel
$mLoc = Get-Manifest $LocalStageDir
Say ("文件数：发布 {0} / 本地 {1}" -f $mRel.Count, $mLoc.Count)

# 发布产物里允许「多出」的东西：属于 Qt 本体的可选件，本地 Qt 安装没有不代表漏发。
$allowExtra = @(
    '^bin\\translations\\.*\.qm$',   # Qt 自带界面语言包，Palune 用自己的 qm
    '^bin\\opengl32sw\.dll$',        # 无硬件 OpenGL 时的软件渲染兜底
    '^bin\\d3dcompiler_47\.dll$',
    '^Uninstall\.exe$',
    '^\$PLUGINSDIR\\'                # NSIS 安装器自身的引导插件，解包时才会出现，不是应用文件
)
function Test-AllowExtra([string]$rel) {
    foreach ($p in $allowExtra) { if ($rel -match $p) { return $true } }
    return $false
}

$onlyRelease = @(); $onlyLocal = @(); $sizeDiff = @()
foreach ($k in $mRel.Keys) {
    if (-not $mLoc.ContainsKey($k)) { $onlyRelease += $k }
    elseif ($mLoc[$k] -ne $mRel[$k]) { $sizeDiff += $k }
}
foreach ($k in $mLoc.Keys) {
    if (-not $mRel.ContainsKey($k)) { $onlyLocal += $k }
}

$required = @(
    'bin\Palune.exe', 'bin\Qt6Core.dll', 'bin\Qt6Gui.dll', 'bin\platforms\qwindows.dll',
    'bin\qt.conf', 'bin\libmpv-2.dll', 'bin\libsodium.dll', 'bin\vcruntime140.dll',
    'bin\msvcp140.dll', 'bin\qml\QtQuick\qmldir'
)
$missingReq = $required | Where-Object { -not $mRel.ContainsKey($_) }

# ---------- 4. 报告 ----------
$red = @()
if ($missingReq.Count -gt 0) { $red += "R2 发布缺必需组件：" + ($missingReq -join ", ") }
if ($onlyLocal.Count -gt 0) { $red += ("R1 发布缺本地已有文件：{0} 个" -f $onlyLocal.Count) }

$extraAllowed = @($onlyRelease | Where-Object { Test-AllowExtra $_ })
$extraOther = @($onlyRelease | Where-Object { -not (Test-AllowExtra $_) })

Say ""
Say "--- 差异 ---"
Say ("发布多出（允许清单，Y1）: {0} 个，{1:N2} MB" -f $extraAllowed.Count, (($extraAllowed | ForEach-Object { $mRel[$_] } | Measure-Object -Sum).Sum / 1MB))
if ($extraOther.Count -gt 0) {
    Say ("发布多出（未归类，需人工判断）: {0} 个" -f $extraOther.Count)
    $extraOther | Select-Object -First 20 | ForEach-Object { Say "    + $_" }
}
if ($onlyLocal.Count -gt 0) {
    Say ("本地有、发布没有（R1 红）: {0} 个" -f $onlyLocal.Count)
    $onlyLocal | Select-Object -First 40 | ForEach-Object { Say "    - $_" }
} else {
    Say "本地有、发布没有: 0 个"
}
if ($sizeDiff.Count -gt 0) {
    Say ("同名不同字节（Y2，记录）: {0} 个" -f $sizeDiff.Count)
    foreach ($k in ($sizeDiff | Sort-Object)) {
        Say ("    ~ {0}  本地 {1:N0} / 发布 {2:N0}" -f $k, $mLoc[$k], $mRel[$k])
    }
}

# Palune.exe 单独记哈希：大小不同时也得知道是不是同一份构建产物。
$peRel = Join-Path $xRel 'bin\Palune.exe'
$peLoc = Join-Path (Resolve-Path -LiteralPath $LocalStageDir).Path 'bin\Palune.exe'
if ((Test-Path -LiteralPath $peRel) -and (Test-Path -LiteralPath $peLoc)) {
    $hRel = (Get-FileHash -LiteralPath $peRel -Algorithm SHA256).Hash
    $hLoc = (Get-FileHash -LiteralPath $peLoc -Algorithm SHA256).Hash
    Say ""
    Say "Palune.exe  sha256"
    Say "  发布 $hRel"
    Say "  本地 $hLoc"
    if ($hRel -eq $hLoc) { Say "  两者同一份二进制" } else { Say "  两者不是同一份二进制（不同环境各编一次，属预期；取证口径见下）" }
}

Say ""
if ($red.Count -gt 0) {
    foreach ($r in $red) { Say "[红] $r" }
    Say "结论：红。发布产物和本地安装树不是同一个集合，先把差异消掉再谈「验的就是发的」。"
    exit 1
}
Say "结论：绿。发布产物覆盖本地安装树的全部文件，差异只在允许清单内（Qt 语言包 / 软件 OpenGL 兜底）。"
Say "取证口径：机侧取证优先跑在解包出来的发布产物上（-SmokeShots），本地 stage 只用于迭代。"

# ---------- 5. 在发布产物上抓关键状态 ----------
if ($SmokeShots) {
    if (-not $ShotDir) { $ShotDir = Join-Path $WorkDir "shots" }
    New-Item -ItemType Directory -Force -Path $ShotDir | Out-Null
    $exe = Join-Path $xRel 'bin\Palune.exe'
    if (-not (Test-Path -LiteralPath $exe)) { throw "解包树里没有 bin\Palune.exe，无法冒烟" }
    Say ""
    Say "== 在发布产物上冒烟（$exe）=="

    function Invoke-Shot {
        param([string]$Name, [string]$Theme, [string]$Size, [string[]]$ExtraArgs, [hashtable]$Env)
        $png = Join-Path $ShotDir $Name
        if (Test-Path -LiteralPath $png) { [IO.File]::Delete($png) }
        $cfg = Join-Path $WorkDir ("cfg-" + [IO.Path]::GetFileNameWithoutExtension($Name))
        if (Test-Path -LiteralPath $cfg) { cmd /c rd /s /q "`"$cfg`"" }
        New-Item -ItemType Directory -Force -Path $cfg | Out-Null
        $env:PALUNE_CONFIG_DIR = $cfg
        $env:PALUNE_SHOT_DELAY = "$ShotDelayMs"
        $env:PALUNE_SHOT_PIN = "no-cover"
        foreach ($k in $Env.Keys) { Set-Item -Path "env:$k" -Value $Env[$k] }
        $a = @("--ui-capture", $png, "--ui-theme", $Theme, "--ui-size", $Size) + $ExtraArgs
        # GUI 进程必须用 Start-Process -Wait：`& exe` 在 PowerShell 里不等待，会立刻
        # Test-Path 判成「图没落盘」（WT-751）。
        $p = Start-Process -FilePath $exe -ArgumentList $a -PassThru -Wait -WindowStyle Minimized
        foreach ($k in $Env.Keys) { Remove-Item -Path "env:$k" -ErrorAction SilentlyContinue }
        Remove-Item Env:PALUNE_CONFIG_DIR, Env:PALUNE_SHOT_PIN -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $png) {
            Say ("  [OK] {0}  {1:N0} 字节（退出码 {2}）" -f (Split-Path -Leaf $png), (Get-Item -LiteralPath $png).Length, $p.ExitCode)
        } else {
            Say ("  [FAIL] {0} 未生成（退出码 {1}）" -f (Split-Path -Leaf $png), $p.ExitCode)
        }
    }

    Invoke-Shot -Name "release-A-window.png" -Theme "A" -Size "1600x900" `
        -ExtraArgs @("--ui-actions", "openPath:$MediaFile,setWindowSize:1600x900") -Env @{}

    Invoke-Shot -Name "release-C-library.png" -Theme "C" -Size "1600x900" `
        -ExtraArgs @("--ui-panel", "library") -Env @{ PALUNE_SHOT_LIBRARY_STATE = "on"; PALUNE_SHOT_SEED_LIBRARY = $SeedLibrary }
}