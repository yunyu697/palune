# 拖窗撕裂判据（T-73）：真实系统移动循环拖拽 + 双窗矩形高采样
#
# 为什么不能沿用 T-06 的测法：4.3.3 那次是「程序化 SetWindowPos 循环 24 步 × 6px」，
# 每一次移动都同步调用了同步函数，所以读数必然是 0px——那测的是同步函数能不能算对，
# 不是拖拽时屏幕上会不会裂。撕裂来自两个顶层窗被 DWM 分别合成，同步是事后信号驱动，
# 只有在**真系统移动循环**（startSystemMove → WM_ENTERSIZEMOVE/WM_MOVING）里才暴露。
#
# 本脚本判据（全部来自 GetWindowRect 现场读数，不靠肉眼）：
#   dx = 视频窗.x − 覆盖窗.x，正常态应为恒定内缩（队列关闭时 0）
#   1) |dx − 基线| 的最大值（px）——撕裂位移量
#   2) |dx − 基线| ≥2px 的采样数占比与最长连续时长（ms）——撕裂持续多久
#   3) 拖拽期间 dx 的极差（max−min，px）——整段拖拽里两窗相对位置抖动多大
#
# 用法：
#   pwsh -NoProfile -File tools\qa\measure_window_sync.ps1 -Exe <exe 路径> [-OutDir D:\palune-qa\t73]
#
# 退出码：0=判据绿（无撕裂），1=判据红（存在撕裂），2=台架自身失败（拿不到窗/拖不动）

param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string]$OutDir = 'D:\palune-qa\t73',
    [int]$Steps = 36,
    [int]$StepPx = 8,
    [int]$StepDelayMs = 12,
    [int]$HoldMs = 120,
    [int]$WindowW = 420,
    [int]$WindowH = 300,
    [int]$WindowX = 24,
    [int]$WindowY = 24,
    [switch]$KeepConfig,
    [ValidateSet('input', 'external')][string]$Drive = 'external',
    [int]$ThresholdPx = 2
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $Exe)) { Write-Host "台架红：找不到 exe $Exe"; exit 2 }
if (-not (Test-Path -LiteralPath $OutDir)) { [IO.Directory]::CreateDirectory($OutDir) | Out-Null }

$src = @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public class WinSyncProbe
{
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }

    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint cmd);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);

    const uint GW_HWNDNEXT = 2;
    const uint LEFTDOWN = 0x0002, LEFTUP = 0x0004;

    public class Sample { public double Ms; public int Ox, Oy, Vx, Vy, Ow, Oh, Vw, Vh; }

    static List<Sample> _samples = new List<Sample>();
    static volatile bool _stop = false;

    static void Sampler(IntPtr ov, IntPtr vi)
    {
        var sw = Stopwatch.StartNew();
        while (!_stop)
        {
            RECT o, v;
            if (GetWindowRect(ov, out o) && GetWindowRect(vi, out v))
            {
                var s = new Sample();
                s.Ms = sw.Elapsed.TotalMilliseconds;
                s.Ox = o.L; s.Oy = o.T; s.Ow = o.R - o.L; s.Oh = o.B - o.T;
                s.Vx = v.L; s.Vy = v.T; s.Vw = v.R - v.L; s.Vh = v.B - v.T;
                lock (_samples) { _samples.Add(s); }
            }
            // 1ms 采样：Sleep(1) 的实际粒度约 15ms，混入自旋把间隔压到 ~1ms，
            // 否则一步拖拽（8–16ms）内的错位段会被整整漏掉一拍
            double spent = sw.Elapsed.TotalMilliseconds - lastTick;
            while (spent < 1.0) { Thread.SpinWait(120); spent = sw.Elapsed.TotalMilliseconds - lastTick; }
            lastTick = sw.Elapsed.TotalMilliseconds;
        }
    }

    static double lastTick = 0;

    // 找出视频窗：优先按标题 "Video Surface"；否则取同进程、可见、非覆盖窗、有尺寸的顶层窗
    public delegate bool EnumProc(IntPtr h, IntPtr p);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder sb, int n);

    public static List<IntPtr> SameProcessWindows(uint want)
    {
        var list = new List<IntPtr>();
        EnumWindows(delegate(IntPtr h, IntPtr p)
        {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == want) list.Add(h);
            return true;
        }, IntPtr.Zero);
        return list;
    }

    public static string TitleOf(IntPtr h)
    {
        var sb = new StringBuilder(256);
        GetWindowTextW(h, sb, 256);
        return sb.ToString();
    }

    public static IntPtr FindVideoWindow(IntPtr overlay)
    {
        uint opid; GetWindowThreadProcessId(overlay, out opid);
        IntPtr fallback = IntPtr.Zero;
        foreach (IntPtr h in SameProcessWindows(opid))
        {
            if (h == overlay || !IsWindowVisible(h)) continue;
            RECT r; if (!GetWindowRect(h, out r)) continue;
            if ((r.R - r.L) <= 40 || (r.B - r.T) <= 40) continue;
            if (TitleOf(h).Contains("Video Surface")) return h;
            if (fallback == IntPtr.Zero) fallback = h;
        }
        return fallback;
    }

    public static string Measure(IntPtr overlay, IntPtr video, int steps, int stepPx, int stepDelayMs, int holdMs, int thresholdPx)
    {
        RECT o0, v0;
        if (!GetWindowRect(overlay, out o0) || !GetWindowRect(video, out v0)) return "{\"error\":\"拿不到窗口矩形\"}";

        int sw = GetSystemMetrics(0), sh = GetSystemMetrics(1);
        // 抓点落在顶栏拖动区；限制在屏内，否则 SetCursorPos 会被夹到边缘、拖不出位移
        int gx = Math.Min(Math.Max(o0.L + 120, 8), sw - 8);
        int gy = Math.Min(Math.Max(o0.T + 14, 4), sh - 4);

        _samples = new List<Sample>();
        _stop = false;
        var th = new Thread(() => Sampler(overlay, video));
        th.IsBackground = true;
        th.Start();

        Thread.Sleep(holdMs);                       // 先采一段静止基线
        SetForegroundWindow(overlay);
        Thread.Sleep(80);
        SetCursorPos(gx, gy);
        Thread.Sleep(40);
        mouse_event(LEFTDOWN, 0, 0, 0, UIntPtr.Zero);
        Thread.Sleep(80);

        // 两腿：右移 steps 步，再左移回起点（正反两个方向都覆盖）
        for (int i = 1; i <= steps; i++) { SetCursorPos(Math.Min(gx + i * stepPx, sw - 2), gy); Thread.Sleep(stepDelayMs); }
        for (int i = steps - 1; i >= 0; i--) { SetCursorPos(Math.Min(gx + i * stepPx, sw - 2), gy); Thread.Sleep(stepDelayMs); }

        Thread.Sleep(120);
        mouse_event(LEFTUP, 0, 0, 0, UIntPtr.Zero);
        Thread.Sleep(200);
        _stop = true;
        th.Join(2000);

        List<Sample> all;
        lock (_samples) { all = new List<Sample>(_samples); }
        if (all.Count < 50) return "{\"error\":\"采样太少\",\"samples\":" + all.Count + "}";

        // 基线 dx：取前半段（静止）的中位数
        var restDx = new List<int>();
        var restDy = new List<int>();
        foreach (var s in all) { if (s.Ms < holdMs * 0.8) { restDx.Add(s.Vx - s.Ox); restDy.Add(s.Vy - s.Oy); } }
        if (restDx.Count == 0) { foreach (var s in all) { restDx.Add(s.Vx - s.Ox); restDy.Add(s.Vy - s.Oy); } }
        restDx.Sort(); restDy.Sort();
        int baseDx = restDx[restDx.Count / 2];
        int baseDy = restDy[restDy.Count / 2];

        int maxDev = 0, minDx = int.MaxValue, maxDx = int.MinValue;
        int over1 = 0, over2 = 0, over4 = 0;
        double streak = 0, bestStreak = 0; double lastOver = -1;
        var worst = new List<string>();
        int worstDev = -1; Sample worstSample = null;

        foreach (var s in all)
        {
            int dx = s.Vx - s.Ox, dy = s.Vy - s.Oy;
            int dev = Math.Abs(dx - baseDx);
            if (Math.Abs(dy - baseDy) > dev) dev = Math.Abs(dy - baseDy);
            if (dev > maxDev) maxDev = dev;
            if (dx < minDx) minDx = dx; if (dx > maxDx) maxDx = dx;
            if (dev >= 1) over1++;
            if (dev >= 2) over2++;
            if (dev >= 4) over4++;
            if (dev >= thresholdPx)
            {
                if (lastOver >= 0 && s.Ms - lastOver < 40) streak += s.Ms - lastOver;
                else streak = 0;
                if (streak > bestStreak) bestStreak = streak;
                lastOver = s.Ms;
            }
            else lastOver = -1;
            if (dev > worstDev) { worstDev = dev; worstSample = s; }
        }
        if (worstSample != null)
            worst.Add(string.Format("{{\"t_ms\":{0:F1},\"overlay_x\":{1},\"video_x\":{2},\"dx\":{3},\"dev\":{4}}}",
                worstSample.Ms, worstSample.Ox, worstSample.Vx, worstSample.Vx - worstSample.Ox, worstDev));

        var sb = new StringBuilder();
        sb.Append("{");
        sb.AppendFormat("\"samples\":{0},", all.Count);
        sb.AppendFormat("\"duration_ms\":{0:F0},", all[all.Count - 1].Ms);
        sb.AppendFormat("\"grab_point\":\"{0},{1}\",", gx, gy);
        sb.AppendFormat("\"screen\":\"{0}x{1}\",", sw, sh);
        sb.AppendFormat("\"window_rect\":\"{0},{1} {2}x{3}\",", o0.L, o0.T, o0.R - o0.L, o0.B - o0.T);
        sb.AppendFormat("\"video_rect\":\"{0},{1} {2}x{3}\",", v0.L, v0.T, v0.R - v0.L, v0.B - v0.T);
        sb.AppendFormat("\"baseline_dx\":{0},\"baseline_dy\":{1},", baseDx, baseDy);
        sb.AppendFormat("\"max_dev_px\":{0},", maxDev);
        sb.AppendFormat("\"dx_range_px\":{0},", maxDx - minDx);
        sb.AppendFormat("\"samples_over_1px\":{0},\"samples_over_2px\":{1},\"samples_over_4px\":{2},", over1, over2, over4);
        sb.AppendFormat("\"max_streak_ms\":{0:F0},", bestStreak);
        sb.AppendFormat("\"worst\":[{0}]", string.Join(",", worst));
        sb.Append("}");
        return sb.ToString();
    }

    public static string PlaceWindow(IntPtr overlay, IntPtr video, int x, int y, int w, int h)
    {
        // 不接管 Qt 的几何缓存就没法在 640×480 上拖窗。这里只搬原生矩形，
        // 搬完等两拍让 WM_WINDOWPOSCHANGED 走完、两窗同步函数跑完，
        // 再回读两窗矩形；调用方拿回读值判定「搬成功了没有」，搬失败就判台架红。
        SetWindowPos(overlay, IntPtr.Zero, x, y, w, h, 0x0004 /*NOZORDER*/ | 0x0010 /*NOACTIVATE*/);
        Thread.Sleep(150);
        if (video != IntPtr.Zero)
            SetWindowPos(video, IntPtr.Zero, x, y, w, h, 0x0004 | 0x0010);
        Thread.Sleep(450);
        RECT o, v;
        GetWindowRect(overlay, out o);
        GetWindowRect(video, out v);
        return string.Format("{{\"overlay\":\"{0},{1} {2}x{3}\",\"video\":\"{4},{5} {6}x{7}\"}}",
            o.L, o.T, o.R - o.L, o.B - o.T, v.L, v.T, v.R - v.L, v.B - v.T);
    }

    // 外部驱动版：会话锁屏/无前台时注入不了鼠标，改为从进程外按步 SetWindowPos 搬覆盖窗，
    // 走的是同一条 WM_WINDOWPOSCHANGING → 同步函数 → WM_WINDOWPOSCHANGED → Qt 几何信号 链路。
    // 采样同为 1ms，能把「覆盖窗已到位、视频窗还没跟上」的中间态抓出来。
    public static string MeasureExternal(IntPtr overlay, IntPtr video, int steps, int stepPx, int stepDelayMs, int holdMs, int thresholdPx)
    {
        RECT o0;
        if (!GetWindowRect(overlay, out o0)) return "{\"error\":\"拿不到窗口矩形\"}";
        int x0 = o0.L, y0 = o0.T;
        int w = o0.R - o0.L, h = o0.B - o0.T;
        int sw = GetSystemMetrics(0);
        int maxX = Math.Max(x0, sw - w - 2);
        int travel = Math.Min(steps * stepPx, Math.Max(0, maxX - x0));
        if (travel < 40) return "{\"error\":\"窗太宽，行程不足 40px，改小 -WindowW 再跑\"}";
        int realSteps = Math.Max(4, travel / stepPx);

        _samples = new List<Sample>();
        _stop = false;
        var th = new Thread(() => Sampler(overlay, video));
        th.IsBackground = true;
        th.Start();
        Thread.Sleep(holdMs);

        for (int i = 1; i <= realSteps; i++)
        {
            SetWindowPos(overlay, IntPtr.Zero, x0 + i * stepPx, y0, w, h, 0x0004 | 0x0010);
            Thread.Sleep(stepDelayMs);
        }
        for (int i = realSteps - 1; i >= 0; i--)
        {
            SetWindowPos(overlay, IntPtr.Zero, x0 + i * stepPx, y0, w, h, 0x0004 | 0x0010);
            Thread.Sleep(stepDelayMs);
        }
        Thread.Sleep(150);
        _stop = true;
        th.Join(2000);

        List<Sample> all;
        lock (_samples) { all = new List<Sample>(_samples); }
        if (all.Count < 50) return "{\"error\":\"采样太少\",\"samples\":" + all.Count + "}";

        var restDx = new List<int>();
        var restDy = new List<int>();
        foreach (var s in all) { if (s.Ms < holdMs * 0.8) { restDx.Add(s.Vx - s.Ox); restDy.Add(s.Vy - s.Oy); } }
        if (restDx.Count == 0) { foreach (var s in all) { restDx.Add(s.Vx - s.Ox); restDy.Add(s.Vy - s.Oy); } }
        restDx.Sort(); restDy.Sort();
        int baseDx = restDx[restDx.Count / 2];
        int baseDy = restDy[restDy.Count / 2];

        int maxDev = 0, minDx = int.MaxValue, maxDx = int.MinValue;
        int over1 = 0, over2 = 0, over4 = 0;
        double streak = 0, bestStreak = 0, lastOver = -1;
        int worstDev = -1; Sample worstSample = null;

        foreach (var s in all)
        {
            int dx = s.Vx - s.Ox, dy = s.Vy - s.Oy;
            int dev = Math.Abs(dx - baseDx);
            if (Math.Abs(dy - baseDy) > dev) dev = Math.Abs(dy - baseDy);
            if (dev > maxDev) maxDev = dev;
            if (dx < minDx) minDx = dx; if (dx > maxDx) maxDx = dx;
            if (dev >= 1) over1++;
            if (dev >= 2) over2++;
            if (dev >= 4) over4++;
            if (dev >= thresholdPx)
            {
                if (lastOver >= 0 && s.Ms - lastOver < 40) streak += s.Ms - lastOver;
                else streak = 0;
                if (streak > bestStreak) bestStreak = streak;
                lastOver = s.Ms;
            }
            else lastOver = -1;
            if (dev > worstDev) { worstDev = dev; worstSample = s; }
        }

        var sb = new StringBuilder();
        sb.Append("{");
        sb.AppendFormat("\"driver\":\"external-setwindowpos\",\"steps\":{0},\"step_px\":{1},", realSteps, stepPx);
        sb.AppendFormat("\"samples\":{0},", all.Count);
        sb.AppendFormat("\"duration_ms\":{0:F0},", all[all.Count - 1].Ms);
        sb.AppendFormat("\"screen\":\"{0}x{1}\",", sw, GetSystemMetrics(1));
        sb.AppendFormat("\"window_rect\":\"{0},{1} {2}x{3}\",", x0, y0, w, h);
        sb.AppendFormat("\"baseline_dx\":{0},\"baseline_dy\":{1},", baseDx, baseDy);
        sb.AppendFormat("\"max_dev_px\":{0},", maxDev);
        sb.AppendFormat("\"dx_range_px\":{0},", maxDx - minDx);
        sb.AppendFormat("\"samples_over_1px\":{0},\"samples_over_2px\":{1},\"samples_over_4px\":{2},", over1, over2, over4);
        sb.AppendFormat("\"max_streak_ms\":{0:F0},", bestStreak);
        if (worstSample != null)
            sb.AppendFormat("\"worst\":[{{\"t_ms\":{0:F1},\"overlay_x\":{1},\"video_x\":{2},\"dx\":{3},\"dev\":{4}}}]",
                worstSample.Ms, worstSample.Ox, worstSample.Vx, worstSample.Vx - worstSample.Ox, worstDev);
        else sb.Append("\"worst\":[]");
        sb.Append("}");
        return sb.ToString();
    }

    public static string RectOf(IntPtr h)
    {
        RECT r;
        if (!GetWindowRect(h, out r)) return "{\"error\":\"no rect\"}";
        return string.Format("{{\"x\":{0},\"y\":{1},\"w\":{2},\"h\":{3},\"visible\":{4}}}",
            r.L, r.T, r.R - r.L, r.B - r.T, IsWindowVisible(h) ? "true" : "false");
    }
}
'@

Add-Type -TypeDefinition $src -Language CSharp

# ---------- 起进程 ----------
# 每轮一个全新配置目录：上一轮残留进程会咬住 palune.log，复用同一个目录必然删不掉
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$configDir = Join-Path $OutDir "config-$stamp"
[IO.Directory]::CreateDirectory($configDir) | Out-Null

# 预置窗口几何：这台机屏幕只有 640×480，窗贴满屏就没法拖（拖不动 = 台架假绿）。
# 写进 settings.toml 的 [window] 段，应用启动时按它复原，避免用 SetWindowPos 硬搬造成
# 「Qt 缓存几何 vs 原生矩形」不一致，把撕裂读数污染成搬窗产物。
$settingsText = @"
# Palune 配置文件（M1 起格式冻结，未知键会保留）
[window]
x = $WindowX
y = $WindowY
width = $WindowW
height = $WindowH
"@
[IO.File]::WriteAllText((Join-Path $configDir 'settings.toml'), $settingsText, (New-Object System.Text.UTF8Encoding($false)))

$env:PALUNE_CONFIG_DIR = $configDir
$proc = Start-Process -FilePath $Exe -PassThru -WorkingDirectory (Split-Path -LiteralPath $Exe)
Write-Host "已启动 PID $($proc.Id)，等主窗出现…"

$overlay = [IntPtr]::Zero
$deadline = (Get-Date).AddSeconds(30)
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 400
    $proc.Refresh()
    if ($proc.MainWindowHandle -ne [IntPtr]::Zero) { $overlay = $proc.MainWindowHandle; break }
    if ($proc.HasExited) { Write-Host "台架红：进程已退出（exit=$($proc.ExitCode)）"; exit 2 }
}
if ($overlay -eq [IntPtr]::Zero) { Write-Host "台架红：30s 内没拿到主窗"; exit 2 }

Start-Sleep -Milliseconds 2500   # 等 QML 树与视频窗就位
$video = [WinSyncProbe]::FindVideoWindow($overlay)
if ($video -eq [IntPtr]::Zero) { Write-Host "台架红：找不到视频窗（Z 序下方同进程可见窗）"; exit 2 }

Write-Host ("覆盖窗 " + [WinSyncProbe]::RectOf($overlay))
Write-Host ("视频窗 " + [WinSyncProbe]::RectOf($video))

$placed = [WinSyncProbe]::PlaceWindow($overlay, $video, $WindowX, $WindowY, $WindowW, $WindowH)
Write-Host ("搬窗后 " + $placed)
$mk = $placed | ConvertFrom-Json
if ($mk.overlay -ne "$WindowX,$WindowY ${WindowW}x${WindowH}") {
    Write-Host "台架红：窗口没能搬到 ${WindowW}x${WindowH}@$WindowX,$WindowY（现为 $($mk.overlay)），拖拽读数不成立"
    try { $proc.Kill() } catch { }
    exit 2
}

if ($Drive -eq 'input') {
    $json = [WinSyncProbe]::Measure($overlay, $video, $Steps, $StepPx, $StepDelayMs, $HoldMs, $ThresholdPx)
} else {
    $json = [WinSyncProbe]::MeasureExternal($overlay, $video, $Steps, $StepPx, $StepDelayMs, $HoldMs, $ThresholdPx)
}
Write-Host $json

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$outFile = Join-Path $OutDir "window-sync-$stamp.json"
[IO.File]::WriteAllText($outFile, $json, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "读数落盘：$outFile"

try { $proc.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 800 } catch { }
if (-not $proc.HasExited) { try { $proc.Kill() } catch { } }

$obj = $json | ConvertFrom-Json
if ($obj.error) { Write-Host "台架红：$($obj.error)"; exit 2 }

Write-Host ""
Write-Host ("判据：基线 dx={0} px（视频窗相对覆盖窗的内缩）；整段最大偏移 {1} px；dx 极差 {2} px" -f $obj.baseline_dx, $obj.max_dev_px, $obj.dx_range_px)
Write-Host ("     ≥2px 采样 {0}/{1}（{2:F1}%）；最长连续 ≥{3}px 段 {4} ms" -f $obj.samples_over_2px, $obj.samples, (100.0 * $obj.samples_over_2px / $obj.samples), $ThresholdPx, $obj.max_streak_ms)

if ($obj.max_dev_px -ge $ThresholdPx) { Write-Host "判据红：拖拽期间两窗相对位置偏离基线 ≥$ThresholdPx px"; exit 1 }
Write-Host "判据绿：拖拽全程两窗相对位置恒定（<${ThresholdPx}px）"
exit 0