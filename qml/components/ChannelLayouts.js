.pragma library

// 声道布局 → 喇叭方位表（4.1.0）。
//
// 真值不是「5.1 就画六个格子」，而是 mpv `--audio-channels` 直接收的那套布局名
// （与 ffmpeg 的 channel layout 一一对应）。两者最容易混的一对是 5.1 与 5.1(side)：
//   5.1      = FL FR FC LFE BL BR   —— 环绕在后面（±150°）
//   5.1(side) = FL FR FC LFE SL SR  —— 环绕在两侧（±110°）
// 只数的出个数完全一样，差别全在方位上；声场图画的就是这个差。
//
// 角度按俯视声场：正前 0°，右侧为正。LFE 不占方位（画在圆心下方），
// 所以它不进 ANGLES，但照样进 LAYOUTS —— 喇叭数必须等于布局的标称声道数。
//
// 判据：14 档逐一有映射，缺一档不得静默画空；tools/ci/check_audio_glyphs.py 守这条，
// 并与 SettingsPanel 的声道下拉做双向比对（多一档少一档都红）。

// 方位 → 俯视角（度）
var ANGLES = {
    "FC": 0,
    "FL": -30, "FR": 30,
    "FLC": -15, "FRC": 15,
    "SL": -110, "SR": 110,
    "BL": -150, "BR": 150,
    "BC": 180
}

// 方位 → 摆放几何（半径、块尺寸）。宽声道（FLC/FRC）与后中（BC）挤在顶/底，
// 用更小的块与更近的半径，否则会和 FC、FL/FR 的块叠在一起（4.1.0 渲染实测）。
var SLOT_GEOM = {
    "FC": { r: 48, bw: 14, bh: 9 },
    "FL": { r: 48, bw: 14, bh: 9 },
    "FR": { r: 48, bw: 14, bh: 9 },
    "FLC": { r: 36, bw: 10, bh: 7 },
    "FRC": { r: 36, bw: 10, bh: 7 },
    "SL": { r: 48, bw: 14, bh: 9 },
    "SR": { r: 48, bw: 14, bh: 9 },
    "BL": { r: 44, bw: 14, bh: 9 },
    "BR": { r: 44, bw: 14, bh: 9 },
    "BC": { r: 40, bw: 14, bh: 9 }
}

// 声场里每个实块的标签位（相对块的像素偏移 + 对齐方式）。
//
// 4.1.1 起这张表是唯一真值：画（ChannelField）和判（check_audio_glyphs.py 的出界判据）
// 读同一份，否则改了偏移忘了改门禁，裁切就会一直挂着。
//
// 为什么需要这张表：128 高的画布里，块本身按半径摆，块外只剩十几像素放字。
// 顶部 FC（圆心 66 − 半径 48 = 18）和底部 BC（66 + 40 = 106）正好都在余量最窄处，
// 4.1.0 把 FC 上推到 −14、BC 下推到 +21，字被画布上下缘各切掉一截
// （4.1.1 机侧放大实测：FC 只剩「HL」形、BC 只剩上半）。
var LABEL_OFFSET = {
    // 上下两族沿轴向摆，字放块外侧；余量按「字高 10 / 半高 5 + 1px 呼吸」算。
    "FC": { dx: 0, dy: -11, align: "center" },
    "BC": { dx: 0, dy: 13, align: "center" },
    "BL": { dx: 0, dy: 14, align: "center" },
    "BR": { dx: 0, dy: 14, align: "center" },
    // 宽声道两个块贴在一起，标签必须往圆心侧收、按左右对齐，否则并成一串「FLC FRC」。
    "FLC": { dx: -3, dy: 11, align: "right" },
    "FRC": { dx: 3, dy: 11, align: "left" }
}

// 布局 → 该布局真正有的声道。顺序即绘制顺序（先外后内不影响判读，只为稳定）。
// auto = 不指定，跟随片源：不画喇叭，画「跟随片源」的形态（见 ChannelField）。
var LAYOUTS = {
    "auto": [],
    "mono": ["FC"],
    "stereo": ["FL", "FR"],
    "2.1": ["FL", "FR", "LFE"],
    "3.0": ["FL", "FR", "FC"],
    "4.0": ["FL", "FR", "FC", "BC"],
    "quad": ["FL", "FR", "BL", "BR"],
    "5.0": ["FL", "FR", "FC", "BL", "BR"],
    "5.1": ["FL", "FR", "FC", "LFE", "BL", "BR"],
    "5.1(side)": ["FL", "FR", "FC", "LFE", "SL", "SR"],
    "6.1": ["FL", "FR", "FC", "LFE", "BC", "SL", "SR"],
    "7.0": ["FL", "FR", "FC", "BL", "BR", "SL", "SR"],
    "7.1": ["FL", "FR", "FC", "LFE", "BL", "BR", "SL", "SR"],
    "7.1(wide)": ["FL", "FR", "FC", "LFE", "BL", "BR", "FLC", "FRC"]
}

// 空位：只画「同名不同位」那一对的另一边。
// 早先按「环绕族全集减本布局」算，5.1 会一次点出 SL / SR / BC / FLC / FRC 五个虚框，
// 128 高的图里直接糊成一片（2026-12-25 机侧放大实测）。虚框的语义本来只有一条：
// 「再放宽一档会多出哪两个喇叭」，所以每张图最多两个。
var GHOSTS = {
    "5.0": ["SL", "SR"],
    "5.1": ["SL", "SR"],
    "5.1(side)": ["BL", "BR"],
    "7.0": ["FLC", "FRC"],
    "7.1": ["FLC", "FRC"],
    "7.1(wide)": ["SL", "SR"]
}

function known(layout) {
    return LAYOUTS[layout] !== undefined
}

function speakers(layout) {
    var keys = LAYOUTS[layout]
    // 未知布局按 auto 处理（跟随片源），不返回空数组：空数组会画成一张空声场，
    // 看起来像「这个布局没有喇叭」，比画「跟随片源」更容易读错。
    return keys === undefined ? LAYOUTS["auto"] : keys
}

function hasSpeaker(layout, key) {
    var keys = speakers(layout)
    for (var i = 0; i < keys.length; ++i) {
        if (keys[i] === key)
            return true
    }
    return false
}

// 该布局要不要画空位：查表，别在调用方各自推。
function wantsGhosts(layout) {
    return ghosts(layout).length > 0
}

// 空位：环绕族里本布局没有的那些。语义是「把布局再放宽一档会多出哪些喇叭」。
function ghosts(layout) {
    var g = GHOSTS[layout]
    return g === undefined ? [] : g
}

// 极坐标 → 画布坐标。angle 度数，r 半径；圆心 (cx, cy)。
function pointX(cx, angle, r) {
    return cx + r * Math.sin(angle * Math.PI / 180)
}

function pointY(cy, angle, r) {
    return cy - r * Math.cos(angle * Math.PI / 180)
}

function angleOf(key) {
    var a = ANGLES[key]
    return a === undefined ? 0 : a
}

function geomOf(key) {
    var g = SLOT_GEOM[key]
    return g === undefined ? { r: 44, bw: 14, bh: 9 } : g
}

// 标签位：表里有的按表，没有的（FL/FR/SL/SR）沿方位外推 14px、横向按左右对齐。
// 返回 null 表示「走轴向默认」，调用方自己按 angleOf 算。
function labelOf(key) {
    var spec = LABEL_OFFSET[key]
    return spec === undefined ? null : spec
}