# 设置页窄窗取证（一次性脚本）
# 目的：小屏把设置窗压窄（约 560 逻辑宽）时的排版缺陷取证 + 换页回顶回归。
# 用法：pwsh -File tools/qa/capture_settings_narrow.ps1 -OutDir docs/evidence/ui-narrow-2026-12-16
param(
    [string]$OutDir = 'docs/evidence/ui-narrow-2026-12-16'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$exe = Join-Path $root 'build\Release\Palune.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw "缺少构建产物：$exe" }

$OutDir = [IO.Path]::GetFullPath($OutDir, (Get-Location).Path)
if (-not (Test-Path -LiteralPath $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }
$cfg = Join-Path $root 'qa\cfg-audit'

# Width/Height 是逻辑像素；Scroll=1 表示抓图前先把内容滚到底再切页（验证换页回顶）。
$cases = @(
    @{ Id = 'S1-通用-小窗-主题A';  Theme = 'A'; Page = 0; W = 560; H = 470; Scroll = $false },
    @{ Id = 'S2-通用-小窗-滚后切页-A'; Theme = 'A'; Page = 0; W = 560; H = 470; Scroll = $true },
    @{ Id = 'S3-通用-小窗-主题B';  Theme = 'B'; Page = 0; W = 560; H = 470; Scroll = $false },
    @{ Id = 'S4-通用-小窗-主题C';  Theme = 'C'; Page = 0; W = 560; H = 470; Scroll = $false },
    @{ Id = 'S5-通用-标准-A';      Theme = 'A'; Page = 0; W = 1020; H = 660; Scroll = $false },
    @{ Id = 'S6-存储-小窗-滚后切页-A'; Theme = 'A'; Page = 6; W = 560; H = 470; Scroll = $true }
)

$rows = @()
foreach ($c in $cases) {
    $png = Join-Path $OutDir ($c.Id + '.png')
    $ok = $false
    # 抓图偶发超时（主题切换重建布局时更明显），每个场景最多试 3 次，避免把抖动记成失败。
    for ($attempt = 1; $attempt -le 3 -and -not $ok; $attempt++) {
        Get-Process -Name Palune -ErrorAction SilentlyContinue | Stop-Process -Force
        Start-Sleep -Milliseconds 500

        if (Test-Path -LiteralPath $png) { [IO.File]::Delete($png) }

        $env2 = @{ PALUNE_CONFIG_DIR = $cfg; PALUNE_SETTINGS_PAGE = "$($c.Page)" }
        if ($c.W -gt 0) { $env2['PALUNE_SHOT_SETTINGS_WIDTH'] = "$($c.W)" }
        if ($c.H -gt 0) { $env2['PALUNE_SHOT_SETTINGS_HEIGHT'] = "$($c.H)" }
        if ($c.Scroll) { $env2['PALUNE_SHOT_SETTINGS_SCROLL'] = '1' }

        # Start-Process 用空格拼接参数：路径含空格（本机 "Tyler Zhang"）必须显式加引号，
        # 否则 --ui-capture 的路径被拆成两段，后半段被当成「要打开的文件」，抓图静默失败。
        $q = { param($v) if ($v -match '\s') { '"' + $v + '"' } else { $v } }
        $args = @('--ui-theme', $c.Theme, '--ui-panel', 'settings', '--ui-capture', (& $q $png))
        $p = Start-Process -FilePath $exe -ArgumentList $args -WorkingDirectory (Split-Path $exe -Parent) `
            -PassThru -Environment $env2
        $deadline = (Get-Date).AddSeconds(45)
        while ((Get-Date) -lt $deadline -and -not (Test-Path -LiteralPath $png)) { Start-Sleep -Milliseconds 250 }
        Start-Sleep -Milliseconds 400
        $ok = Test-Path -LiteralPath $png
        Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    }
    if (-not $ok) { $rows += [pscustomobject]@{ Id = $c.Id; Ok = $false; Size = 0 } }
    else { $rows += [pscustomobject]@{ Id = $c.Id; Ok = $true; Size = (Get-Item -LiteralPath $png).Length } }
}

$rows | Format-Table -AutoSize
if ($rows.Where({ -not $_.Ok }).Count -gt 0) { exit 1 }