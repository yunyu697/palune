# Verify a Windows installer end to end: install -> files/shortcuts -> launch -> uninstall.
# Evidence is written as JSON so the release pipeline can upload it.
param(
    [Parameter(Mandatory = $true)][string]$Installer,
    [string]$OutDir = "qa/runtime",
    [string]$InstallDir = "$env:SystemDrive\PaluneVerify",
    [string]$Launcher = "tools/m0/run_hidden_selftest.ps1",
    [int]$TimeoutSec = 60
)

$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$outFull = (Resolve-Path $OutDir).Path
$installerFull = (Resolve-Path $Installer).Path
$commonStart = [Environment]::GetFolderPath("CommonStartMenu")
$commonDesktop = [Environment]::GetFolderPath("CommonDesktopDirectory")
$startMenuDir = Join-Path $commonStart "Programs\Palune"
$startExe = Join-Path $startMenuDir "Palune.lnk"
$startUninstall = Join-Path $startMenuDir "Uninstall Palune.lnk"
$desktopLink = Join-Path $commonDesktop "Palune.lnk"
$uninstaller = Join-Path $InstallDir "uninstall.exe"

function Wait-Gone([string]$Path, [int]$Seconds = 60) {
    for ($i = 0; $i -lt $Seconds; $i++) {
        if (-not (Test-Path $Path)) { return $true }
        Start-Sleep -Seconds 1
    }
    return -not (Test-Path $Path)
}

function Link-Target([string]$Link) {
    if (-not (Test-Path $Link)) { return "" }
    $shell = New-Object -ComObject WScript.Shell
    return $shell.CreateShortcut($Link).TargetPath
}

$evidence = [ordered]@{
    installer = $installerFull
    installDir = $InstallDir
    expectedShortcuts = @($startExe, $startUninstall, $desktopLink)
    installExitCode = $null
    files = [ordered]@{}
    shortcuts = [ordered]@{}
    uninstallEntry = [ordered]@{}
    launch = [ordered]@{}
    uninstall = [ordered]@{}
    verdict = "PENDING"
}

# Clean any previous attempt so results are deterministic.
if (Test-Path $uninstaller) {
    Start-Process -FilePath $uninstaller -ArgumentList "/S" -Wait
    Wait-Gone $InstallDir 60 | Out-Null
}
Remove-Item -Force -ErrorAction SilentlyContinue $startExe, $startUninstall, $desktopLink
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $startMenuDir
if (Test-Path $InstallDir) { Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $InstallDir }

Write-Output "Installing silently to $InstallDir ..."
$proc = Start-Process -FilePath $installerFull -ArgumentList "/S", "/D=$InstallDir" -Wait -PassThru
$evidence.installExitCode = $proc.ExitCode
if ($proc.ExitCode -ne 0) { throw "installer exit code $($proc.ExitCode)" }
Start-Sleep -Seconds 2

$required = @(
    "bin\Palune.exe",
    "bin\Qt6Core.dll",
    "bin\Qt6Gui.dll",
    "bin\Qt6Widgets.dll",
    "bin\Qt6Qml.dll",
    "bin\Qt6Quick.dll",
    "bin\Qt6QuickControls2.dll",
    "bin\platforms\qwindows.dll",
    "bin\qt.conf",
    "bin\vcruntime140.dll",
    "bin\msvcp140.dll",
    "bin\libmpv-2.dll",
    "bin\libsodium.dll",
    "bin\NOTICE.md",
    "uninstall.exe"
)
foreach ($rel in $required) {
    $full = Join-Path $InstallDir $rel
    $evidence.files[$rel] = (Test-Path $full)
}
$qmlDir = Join-Path $InstallDir "bin\qml"
$evidence.files["bin\qml"] = (Test-Path $qmlDir) -and @(Get-ChildItem $qmlDir -Recurse -File -ErrorAction SilentlyContinue).Count -gt 0
# 安装器的落盘自检通过时不写这个文件；出现即表示安装不完整（通常是被安全软件拦截）。
$evidence.files["installCheckLogAbsent"] = -not (Test-Path (Join-Path $InstallDir "install-check.log"))

$evidence.shortcuts["startMenuExe"] = Link-Target $startExe
$evidence.shortcuts["startMenuUninstall"] = Link-Target $startUninstall
$evidence.shortcuts["desktop"] = Link-Target $desktopLink
# 「所有程序」根目录不应出现 Palune 相关链接（模板默认项容易漏到这里）。
$startMenuRoot = Join-Path $commonStart "Programs"
$evidence.shortcuts["startMenuRootStray"] = @(
    Get-ChildItem $startMenuRoot -Filter "*.lnk" -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -like "*Palune*" } | ForEach-Object { $_.FullName }
)

$uninstallKeys = @(
    "HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Palune",
    "HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Palune",
    "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Palune"
)
$evidence.uninstallEntry["uninstallerFile"] = Test-Path $uninstaller
$evidence.uninstallEntry["registryKeys"] = @($uninstallKeys | Where-Object { Test-Path $_ })

# Launch the installed binary through a hidden desktop so no window pops up.
# 主题显式钉死：不钉死就会用当前用户的真实配置（本轮机器上就是 theme=B），
# 于是「A 主题那一遍」名不副实。两遍各用一份临时配置，谁也不依赖机器现状。
$report = Join-Path $outFull "install-launch.json"
if (Test-Path $report) { [IO.File]::Delete($report) }
$themeADir = Join-Path $outFull "cfg-theme-a"
New-Item -ItemType Directory -Force -Path $themeADir | Out-Null
Set-Content -LiteralPath (Join-Path $themeADir "settings.toml") `
    -Value "[ui]`ntheme = `"A`"`n" -Encoding UTF8
Write-Output "Launching installed binary (theme A) ..."
$env:PALUNE_CONFIG_DIR = $themeADir
& $Launcher -Exe (Join-Path $InstallDir "bin\Palune.exe") -Mode "m2-config-check" `
    -Report $report -WorkingDir $InstallDir -TimeoutSec $TimeoutSec
$launchCode = $LASTEXITCODE
Remove-Item Env:\PALUNE_CONFIG_DIR -ErrorAction SilentlyContinue
$launchReport = if (Test-Path $report) { Get-Content $report -Raw | ConvertFrom-Json } else { $null }
# 崩溃记录优先于报告：报告是在收尾之前写出的，进程在析构阶段崩掉时报告仍是 PASS。
# 只看报告会让「报告 PASS、退出码 3」这种组合混过去（本轮 B 皮肤关窗崩溃就是这个形态）。
$crashA = @(Get-ChildItem (Join-Path $themeADir "crashes") -Filter "crash-*.json" -ErrorAction SilentlyContinue)
$evidence.launch["crashFiles"] = @($crashA | ForEach-Object { $_.Name })
if ($launchCode -ne 0 -and $null -ne $launchReport -and $launchReport.verdict -eq "PASS") {
    Write-Output "::error::theme A 自检报告 PASS 但进程退出码 $launchCode；退出码优先，判失败"
}
$evidence.launch["exitCode"] = $launchCode
$evidence.launch["report"] = $launchReport
$evidence.launch["ok"] = ($launchCode -eq 0) -and $null -ne $launchReport -and
    $launchReport.verdict -eq "PASS" -and $launchReport.theme -eq "A" -and $crashA.Count -eq 0

# 第二个主题：C。历史门禁只用干净配置起窗，而干净配置会回退到布局 A，第二个布局的收尾缺陷
# （2026-12-19 实测：Component.onDestruction 回调在覆盖窗销毁途中 SIGABRT，退出码 3）
# 一直漏网。这里补一次 [ui] theme="C" 的起窗，退出码必须同为 0。
$themeCDir = Join-Path $outFull "cfg-theme-c"
New-Item -ItemType Directory -Force -Path $themeCDir | Out-Null
Set-Content -LiteralPath (Join-Path $themeCDir "settings.toml") `
    -Value "[ui]`ntheme = `"C`"`n" -Encoding UTF8
$reportC = Join-Path $outFull "install-launch-theme-c.json"
if (Test-Path $reportC) { [IO.File]::Delete($reportC) }
Write-Output "Launching installed binary (theme C) ..."
$env:PALUNE_CONFIG_DIR = $themeCDir
& $Launcher -Exe (Join-Path $InstallDir "bin\Palune.exe") -Mode "m2-config-check" `
    -Report $reportC -WorkingDir $InstallDir -TimeoutSec $TimeoutSec
$launchCodeC = $LASTEXITCODE
Remove-Item Env:\PALUNE_CONFIG_DIR -ErrorAction SilentlyContinue
$launchReportC = if (Test-Path $reportC) { Get-Content $reportC -Raw | ConvertFrom-Json } else { $null }
$crashC = @(Get-ChildItem (Join-Path $themeCDir "crashes") -Filter "crash-*.json" -ErrorAction SilentlyContinue)
if ($launchCodeC -ne 0 -and $null -ne $launchReportC -and $launchReportC.verdict -eq "PASS") {
    Write-Output "::error::theme C 自检报告 PASS 但进程退出码 $launchCodeC；退出码优先，判失败"
}
$evidence.launch["themeC"] = @{
    exitCode   = $launchCodeC
    report     = $launchReportC
    crashFiles = @($crashC | ForEach-Object { $_.Name })
    ok         = ($launchCodeC -eq 0) -and $null -ne $launchReportC -and
                 $launchReportC.verdict -eq "PASS" -and $launchReportC.theme -eq "C" -and
                 $crashC.Count -eq 0
}

# 第三段：已移除的旧值。4.9.0-beta21 删掉 B 主题，老用户的 settings.toml 里仍可能写着
# theme = "B"。它当初合法，所以既不能崩、也不能被报成「非法主题值」——必须静默落到 A 并写回。
$legacyDir = Join-Path $outFull "cfg-theme-legacy-b"
New-Item -ItemType Directory -Force -Path $legacyDir | Out-Null
Set-Content -LiteralPath (Join-Path $legacyDir "settings.toml") `
    -Value "[ui]`ntheme = `"B`"`n" -Encoding UTF8
$reportLegacy = Join-Path $outFull "install-launch-theme-legacy-b.json"
if (Test-Path $reportLegacy) { [IO.File]::Delete($reportLegacy) }
Write-Output "Launching installed binary (legacy theme B) ..."
$env:PALUNE_CONFIG_DIR = $legacyDir
& $Launcher -Exe (Join-Path $InstallDir "bin\Palune.exe") -Mode "m2-config-check" `
    -Report $reportLegacy -WorkingDir $InstallDir -TimeoutSec $TimeoutSec
$launchCodeLegacy = $LASTEXITCODE
Remove-Item Env:\PALUNE_CONFIG_DIR -ErrorAction SilentlyContinue
$launchReportLegacy = if (Test-Path $reportLegacy) { Get-Content $reportLegacy -Raw | ConvertFrom-Json } else { $null }
$crashLegacy = @(Get-ChildItem (Join-Path $legacyDir "crashes") -Filter "crash-*.json" -ErrorAction SilentlyContinue)
$legacyToml = Join-Path $legacyDir "settings.toml"
$legacyRewritten = (Test-Path $legacyToml) -and
    ((Get-Content $legacyToml -Raw) -match 'theme\s*=\s*"A"')
$evidence.launch["legacyThemeB"] = @{
    exitCode        = $launchCodeLegacy
    report          = $launchReportLegacy
    crashFiles      = @($crashLegacy | ForEach-Object { $_.Name })
    rewrittenToA    = $legacyRewritten
    ok              = ($launchCodeLegacy -eq 0) -and $null -ne $launchReportLegacy -and
                      $launchReportLegacy.verdict -eq "PASS" -and $launchReportLegacy.theme -eq "A" -and
                      $legacyRewritten -and $crashLegacy.Count -eq 0
}

# 安装树里的 QML 全量加载自检：任何 QML 编译错误都意味着窗口起不来，
# 必须在发布前失败，而不是等用户双击时静默退出。
$qmlReport = Join-Path $outFull "install-qml-check.json"
Remove-Item -Force -ErrorAction SilentlyContinue $qmlReport
Write-Output "Checking installed QML ..."
$qmlProc = Start-Process -FilePath (Join-Path $InstallDir "bin\Palune.exe") `
    -ArgumentList "--qml-check", "--report", "`"$qmlReport`"" `
    -WorkingDirectory (Join-Path $InstallDir "bin") -Wait -PassThru
$qmlJson = if (Test-Path $qmlReport) { Get-Content $qmlReport -Raw | ConvertFrom-Json } else { $null }
$evidence.launch["qmlCheckExitCode"] = $qmlProc.ExitCode
$evidence.launch["qmlCheckOk"] = ($qmlProc.ExitCode -eq 0) -and $null -ne $qmlJson -and $qmlJson.ok -eq $true
$evidence.launch["qmlCheckFiles"] = if ($qmlJson) { $qmlJson.count } else { 0 }

# Uninstall and confirm shortcuts + files disappear.
Write-Output "Uninstalling silently ..."
Start-Process -FilePath $uninstaller -ArgumentList "/S" -Wait
$installGone = Wait-Gone $InstallDir 90
Start-Sleep -Seconds 2
$evidence.uninstall["installDirGone"] = $installGone
$evidence.uninstall["startMenuGone"] = -not (Test-Path $startMenuDir)
$evidence.uninstall["desktopGone"] = -not (Test-Path $desktopLink)

$filesOk = -not ($evidence.files.Values | Where-Object { -not $_ })
$startOk = ($evidence.shortcuts.startMenuExe -like "*\bin\Palune.exe")
$desktopOk = ($evidence.shortcuts.desktop -like "*\bin\Palune.exe")
$uninstallOk = $evidence.uninstallEntry.uninstallerFile -and
    ($evidence.uninstallEntry.registryKeys.Count -ge 1)
$uninstallClean = $evidence.uninstall.installDirGone -and $evidence.uninstall.startMenuGone -and
    $evidence.uninstall.desktopGone

$noStray = @($evidence.shortcuts.startMenuRootStray).Count -eq 0
$pass = ($evidence.installExitCode -eq 0) -and $filesOk -and $startOk -and $desktopOk -and $noStray -and
    $uninstallOk -and $evidence.launch.ok -and $evidence.launch.themeC.ok -and
    $evidence.launch.legacyThemeB.ok -and
    $evidence.launch.qmlCheckOk -and $uninstallClean
$evidence.verdict = if ($pass) { "PASS" } else { "FAIL" }

$json = $evidence | ConvertTo-Json -Depth 6
$json | Set-Content -Path (Join-Path $outFull "windows-install-evidence.json") -Encoding UTF8
Write-Output $json
if (-not $pass) { exit 2 }
