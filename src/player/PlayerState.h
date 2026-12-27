#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace palune {

class MpvClient;

// 播放状态的唯一界面出口（4.5.0 / T-32 第二面）。
//
// 为什么需要它：界面此前散着 138 处 `player.xxx`，每个控件各自读内核属性、各自拼
// 「音轨：3 条」这种文案。同一个状态在两个地方各写一遍判据，就必然出现「控制条说
// 有字幕、菜单说没有」这类打架，而且改一个口径要满仓库找。
//
// 这一层只做三件事，不做第四件：
//   1. 一处订阅：MpvClient 的信号只在这里 connect 一次，界面不直接听内核；
//   2. 一处派生：`什么算非默认状态`（非默认倍速 / 字幕关了 / 走软解 / 非首条音轨）
//      的判据只写在 chipKeys()，别处不许再写第二份；
//   3. 一处改名：内核属性名（`hwdec` / `audioTracks`）到这里换成界面用语
//      （`hwdecActive` / `audioTrackIndex`），界面不再依赖 mpv 的字段形状。
//
// 刻意不做的事：不在这里拼中文/英文文案。文案留在 QML 用 qsTr 出，否则 i18n 会被
// 劈成两半（C++ 一半、.ts 一半），翻译漏掉也不报错。chipKeys 只给键名。
class PlayerState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool hasFile READ hasFile NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    Q_PROPERTY(bool live READ live NOTIFY changed)
    Q_PROPERTY(double position READ position NOTIFY changed)
    Q_PROPERTY(double duration READ duration NOTIFY changed)
    Q_PROPERTY(double speed READ speed NOTIFY changed)
    Q_PROPERTY(double volume READ volume NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    // 音轨：数量、当前选中的第几条（1 基，0 = 没有/未知）、名字（标题优先，退回语言码）。
    Q_PROPERTY(int audioTrackCount READ audioTrackCount NOTIFY changed)
    Q_PROPERTY(int audioTrackIndex READ audioTrackIndex NOTIFY changed)
    Q_PROPERTY(QString audioTrackName READ audioTrackName NOTIFY changed)
    // 字幕：数量、是否正显示（有轨且被选中才算显示）。
    Q_PROPERTY(int subtitleTrackCount READ subtitleTrackCount NOTIFY changed)
    Q_PROPERTY(bool subtitlesOn READ subtitlesOn NOTIFY changed)
    Q_PROPERTY(QString subtitleTrackName READ subtitleTrackName NOTIFY changed)
    // 解码：hwdecActive = 内核确实在用硬解（hwdec 非 no/空）；hwdecMode 是内核原值。
    Q_PROPERTY(bool hwdecActive READ hwdecActive NOTIFY changed)
    Q_PROPERTY(QString hwdecMode READ hwdecMode NOTIFY changed)
    Q_PROPERTY(QString videoCodec READ videoCodec NOTIFY changed)
    // A-B 循环是否正在进行（4.6.0 / T-58）：B 点已设置就算「在循环」。
    // 界面不再各自写 `player.abLoopB >= 0`——三皮肤同一判据一次定义。
    Q_PROPERTY(bool abLoopActive READ abLoopActive NOTIFY changed)
    // 非默认状态清单，按优先级排好序（见 .cpp 的 chipKeys()）。界面只负责翻文案。
    Q_PROPERTY(QStringList chipKeys READ chipKeys NOTIFY changed)
    Q_PROPERTY(bool buffering READ buffering NOTIFY changed)
    Q_PROPERTY(int bufferingPercent READ bufferingPercent NOTIFY changed)

public:
    explicit PlayerState(MpvClient *player, QObject *parent = nullptr);

    bool hasFile() const;
    bool paused() const;
    bool live() const;
    double position() const;
    double duration() const;
    double speed() const;
    double volume() const;
    bool muted() const;
    int audioTrackCount() const;
    int audioTrackIndex() const;
    QString audioTrackName() const;
    int subtitleTrackCount() const;
    bool subtitlesOn() const;
    QString subtitleTrackName() const;
    bool hwdecActive() const;
    QString hwdecMode() const;
    QString videoCodec() const;
    bool abLoopActive() const;
    QStringList chipKeys() const;
    bool buffering() const;
    int bufferingPercent() const;

signals:
    // 单一信号：所有属性共用。属性多、变化碎（位置每 100ms 一次），逐属性建信号
    // 只会让 QML 绑定数量翻倍；这里让 QML 只在真正读的字段上产生绑定开销。
    void changed();

private:
    MpvClient *m_player = nullptr;
    QString trackName(const QVariantList &tracks, bool wantSelected, int *index) const;
};

} // namespace palune