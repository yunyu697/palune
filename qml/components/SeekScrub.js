.pragma library

// 进度条的「落定」判据：松手之后，滑块该显示哪里。
//
// 背景（4.9.0 T-103，T-111 后仍是同一条判据）：拖动时预览比例跟着指针走、画面由 scrub* 带过去
// （MpvClient 单飞精确 seek），而 mpv 的 `position` 只在解码到位后才变。松手那一刻如果把
// 拖动比例清零、直接回到 `position`，滑块仍会先弹回**旧的**实时位置、等最后一次精确 seek
// 完成再跳过去——读起来就是「拖完卡一下、不跟手」。位置并没有算错，错的是「松手瞬间该用谁的数」。
//
// 口径：松手后进入**待落定**——滑块停在落点，等 `position` 追上来（或超时）再交还实时值。
// 三个量都在这里判一次，谁要显示位置谁来问：
//   - `frame()`   这一帧该画的比例与该显示的时间；
//   - `settled()` 是否已经落定（QML 用它决定什么时候把 pending 清掉）。
//
// 容差与超时不是设计令牌：前者是「解码到位的判定粒度」，后者是「不许挂死」的兜底，
// 都跟皮肤、密度、窗宽无关，故留在本文件。

// position 与目标差多少秒算到位。太小会被浮点抖动卡住，太大则看得出回跳。
var SETTLE_TOLERANCE_SEC = 0.35;
// 迟迟不到位（长 GOP 片源、网络流、卡顿）也不许一直挂着落点。
var SETTLE_TIMEOUT_MS = 4000;

function clamp01(v) {
    if (!(v > 0))
        return 0;
    return v > 1 ? 1 : v;
}

// 落点是否已经用完（该交还实时位置了）。
// pendingRatio < 0 表示当前没有落点，直接算落定。
function settled(pendingRatio, pendingAt, nowMs, position, duration, fastSeek) {
    if (fastSeek)
        return true;
    if (!(pendingRatio >= 0))
        return true;
    if (pendingAt > 0 && nowMs - pendingAt > SETTLE_TIMEOUT_MS)
        return true;
    if (!(duration > 0))
        return true;
    return Math.abs(position - pendingRatio * duration) <= SETTLE_TOLERANCE_SEC;
}

// 这一帧该显示什么。
//   dragRatio    >= 0 表示正在拖动（拖动优先，落点让位）
//   pendingRatio >= 0 表示刚松手、还在等播放器到位
//   position/duration 播放器读数（秒）
// 返回 { ratio, time, pending }：ratio 画滑块与填充，time 给时间标签，pending 说明现在是「等」的状态。
function frame(dragRatio, pendingRatio, pendingAt, nowMs, position, duration, fastSeek) {
    if (!(duration > 0))
        return { ratio: 0, time: 0, pending: false };
    if (dragRatio >= 0) {
        const dragged = clamp01(dragRatio);
        return { ratio: dragged, time: dragged * duration, pending: false };
    }
    if (!settled(pendingRatio, pendingAt, nowMs, position, duration, fastSeek)) {
        const target = clamp01(pendingRatio);
        return { ratio: target, time: target * duration, pending: true };
    }
    // mpv 刚起或刚换片时 `position` 可能是 -1（还没加载），也可能因为浮点落在
    // duration 外一点点。标签要画在轨道里，所以这里一并夹住，别把 -1 交给 fmtTime。
    const live = Math.min(Math.max(position, 0), duration);
    return { ratio: clamp01(live / duration), time: live, pending: false };
}
