#include "player/PlayerState.h"

#include <QVariantMap>

#include "mpv/MpvClient.h"

namespace palune {

PlayerState::PlayerState(MpvClient *player, QObject *parent)
    : QObject(parent)
    , m_player(player)
{
    if (!m_player)
        return;

    // 一处订阅：界面不再各自 connect 内核信号。
    // 全部收敛成 changed()，因为属性之间本来就互相牵连（换文件会同时改音轨/字幕/
    // 解码/时长），逐信号转发只会漏掉「换文件时某个字段没刷新」。
    connect(m_player, &MpvClient::positionChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::durationChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::pausedChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::liveChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::volumeChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::mutedChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::speedChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::filePathChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::tracksChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::videoInfoChanged, this, &PlayerState::changed);
    connect(m_player, &MpvClient::bufferingChanged, this, &PlayerState::changed);
    // A-B 循环（4.6.0 / T-58）：三皮肤的「正在循环」信号都从这里来，
    // 漏一条 connect 就会变成「状态带了但循环结束不消失」。
    connect(m_player, &MpvClient::abLoopChanged, this, &PlayerState::changed);
}

bool PlayerState::hasFile() const
{
    return m_player && !m_player->filePath().isEmpty();
}

bool PlayerState::paused() const
{
    return m_player ? m_player->paused() : true;
}

bool PlayerState::live() const
{
    return m_player ? m_player->live() : false;
}

double PlayerState::position() const
{
    return m_player ? m_player->position() : 0.0;
}

double PlayerState::duration() const
{
    return m_player ? m_player->duration() : 0.0;
}

double PlayerState::speed() const
{
    return m_player ? m_player->speed() : 1.0;
}

double PlayerState::volume() const
{
    return m_player ? m_player->volume() : 0.0;
}

bool PlayerState::muted() const
{
    return m_player ? m_player->muted() : false;
}

int PlayerState::audioTrackCount() const
{
    return m_player ? m_player->audioTracks().size() : 0;
}

// 选中轨是第几条（1 基）。没有选中轨时返回 0——界面据此区分「没选」和「选了第一条」。
int PlayerState::audioTrackIndex() const
{
    if (!m_player)
        return 0;
    int index = 0;
    trackName(m_player->audioTracks(), true, &index);
    return index;
}

QString PlayerState::audioTrackName() const
{
    if (!m_player)
        return QString();
    return trackName(m_player->audioTracks(), true, nullptr);
}

int PlayerState::subtitleTrackCount() const
{
    return m_player ? m_player->subtitleTracks().size() : 0;
}

bool PlayerState::subtitlesOn() const
{
    if (!m_player)
        return false;
    int index = 0;
    trackName(m_player->subtitleTracks(), true, &index);
    return index > 0;
}

QString PlayerState::subtitleTrackName() const
{
    if (!m_player)
        return QString();
    return trackName(m_player->subtitleTracks(), true, nullptr);
}

bool PlayerState::hwdecActive() const
{
    if (!m_player)
        return false;
    const QString mode = m_player->hwdec().trimmed().toLower();
    // mpv 的 hwdec 语义：空 / "no" = 软解；"auto" / "auto-safe" / "d3d11va" 等都算开了。
    // 但 "auto" 只是「允许」，不代表这条片子实际用上了——实际生效与否只有内核的
    // `hwdec-current` 能回答，这层拿不到（MpvClient 没有这个属性），所以这里只报
    // 「有没有启用硬解」，不谎报「正在硬解」。
    return !mode.isEmpty() && mode != QStringLiteral("no");
}

QString PlayerState::hwdecMode() const
{
    return m_player ? m_player->hwdec() : QString();
}

QString PlayerState::videoCodec() const
{
    return m_player ? m_player->videoCodec() : QString();
}

// 「A-B 循环是否在进行」：B 点已设（>= 0）即算。A 点单独存在不算循环——那只是
// 「选好了起点还在等终点」，此时界面上不该出现「循环中」的说法。
bool PlayerState::abLoopActive() const
{
    return m_player && m_player->abLoopB() >= 0.0;
}

bool PlayerState::buffering() const
{
    return m_player ? m_player->cacheBuffering() : false;
}

int PlayerState::bufferingPercent() const
{
    return m_player ? m_player->bufferingPercent() : 0;
}

// 「什么算需要说出来的非默认状态」——全仓库只在这一处定义。
// 顺序即优先级：控制条位置有限，先保字幕（最容易误以为没字幕的），再保音轨，最后解码。
// 静音、倍速不在这里：它们在控制条上本来就有常显件（静音键 active 态、倍速胶囊），
// 再出一道胶囊就是同一事实说两遍。
QStringList PlayerState::chipKeys() const
{
    QStringList keys;
    if (!hasFile())
        return keys;

    // A-B 循环排第一：它改变的是「片子怎么放」，用户最可能不知道自己进了循环
    //（按了 [ 和 ] 就走开了），也最需要一键退出。
    if (abLoopActive())
        keys << QStringLiteral("abLoop");
    if (subtitleTrackCount() > 0 && !subtitlesOn())
        keys << QStringLiteral("subtitleOff");
    if (audioTrackCount() > 1 && audioTrackIndex() > 1)
        keys << QStringLiteral("audioAlt");
    if (!videoCodec().isEmpty() && !hwdecActive())
        keys << QStringLiteral("softDecode");
    return keys;
}

// 取某条轨的名字：标题优先，退回语言码，再退回「第 N 条」由界面拼。
// wantSelected = true 时找 selected 那一条；index 回填 1 基序号（0 = 没找到）。
QString PlayerState::trackName(const QVariantList &tracks, bool wantSelected, int *index) const
{
    if (index)
        *index = 0;
    for (int i = 0; i < tracks.size(); ++i) {
        const QVariantMap track = tracks.at(i).toMap();
        if (wantSelected && !track.value(QStringLiteral("selected")).toBool())
            continue;
        if (index)
            *index = i + 1;
        const QString title = track.value(QStringLiteral("title")).toString().trimmed();
        if (!title.isEmpty())
            return title;
        return track.value(QStringLiteral("lang")).toString().trimmed();
    }
    return QString();
}

} // namespace palune