// Linux 后端：MPRIS2（D-Bus 服务 org.mpris.MediaPlayer2.palune）。
//
// 为什么是 MPRIS：Linux 桌面的媒体键、锁屏部件、KDE/GNOME 媒体面板、蓝牙耳机按键
// 以及 playerctl 全部只认 MPRIS 服务。没有它，这些入口要么什么都不投，要么投给
// 别的播放器；用 X11 全局热键抢键在 Wayland 上直接不成立。
//
// 语义与 Windows SMTC 对齐：
//   title 为空       → Metadata 里只有 NoTrack（面板显示「无曲目」）
//   设置里关掉开关    → 注销 D-Bus 服务（面板里整个播放器消失，媒体键交还系统）
//   没有上一集/下一集 → CanGoNext/CanGoPrevious 为 false（面板置灰）
//
// 为什么 PropertiesChanged 不一秒一刷：Position 按规范由客户端自己推算，
// 只有元数据/状态/capability 变了才发通知；每秒刷一遍会让面板持续重绘。

#include "SystemMediaControls_p.h"

#ifdef __linux__

#ifndef PALUNE_HAVE_QTDBUS
// 构建机上没有 Qt6DBus 时退化：本平台无实现，设置里那行不显示（而不是编译失败）。
namespace palune {
bool smcBackendAvailable()
{
    return false;
}
SmcBackend *createSmcBackend()
{
    return nullptr;
}
} // namespace palune

#else

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QRegularExpression>
#include <QThread>
#include <QVariantMap>

namespace palune {
namespace {

constexpr const char *kService = "org.mpris.MediaPlayer2.palune";
constexpr const char *kPath = "/org/mpris/MediaPlayer2";
constexpr const char *kPlayerIface = "org.mpris.MediaPlayer2.Player";
constexpr const char *kNoTrack = "/org/mpris/MediaPlayer2/TrackList/NoTrack";
constexpr const char *kProbeConnection = "palune-mpris-probe";

// `a{sv}` 读回来可能是已解好的 QVariantMap，也可能是包着原始签名的 QDBusArgument。
// 直接 qdbus_cast<QVariantMap>(QVariant) 遇到前一种会静默返回空表（不报错），
// 于是系统侧读数是「什么都没有」、断言全红而原因看不出来。两种形态都认。
QVariantMap dbusMap(const QVariant &value)
{
    if (value.metaType().id() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument arg = value.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::MapType)
            return qdbus_cast<QVariantMap>(arg);
        return {};
    }
    return value.toMap();
}

// 同理：`as` 可能是 QStringList，也可能是 QDBusArgument。
QStringList dbusStringList(const QVariant &value)
{
    if (value.metaType().id() == qMetaTypeId<QDBusArgument>()) {
        const QDBusArgument arg = value.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::ArrayType)
            return qdbus_cast<QStringList>(arg);
        return {};
    }
    return value.toStringList();
}

} // namespace

class SmcLinuxBackend;

// org.mpris.MediaPlayer2：应用级能力。CanQuit/CanRaise 都是 false——面板上的
// 「退出」「窗口前置」我们还没有可靠的落点，宁可如实报不支持，也不做一个点了
// 没反应（或把未保存状态弄丢）的假按钮。
class MprisRootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit)
    Q_PROPERTY(bool CanRaise READ canRaise)
    Q_PROPERTY(bool HasTrackList READ hasTrackList)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes)
public:
    explicit MprisRootAdaptor(QObject *parent)
        : QDBusAbstractAdaptor(parent)
    {
    }

    bool canQuit() const { return false; }
    bool canRaise() const { return false; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("Palune"); }
    QString desktopEntry() const { return QStringLiteral("palune"); }
    QStringList supportedUriSchemes() const { return { QStringLiteral("file") }; }
    // 声明空列表：MPRIS 允许不支持 OpenUri 的播放器这么做，客户端会退回直接传路径。
    QStringList supportedMimeTypes() const { return {}; }

public slots:
    void Raise() {}
    void Quit() {}
};

// org.mpris.MediaPlayer2.Player：播放控制与元数据。
class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus NOTIFY propertiesChanged)
    Q_PROPERTY(QString LoopStatus READ loopStatus)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(bool Shuffle READ shuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata NOTIFY propertiesChanged)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double Volume READ volume WRITE setVolume NOTIFY propertiesChanged)
    Q_PROPERTY(double MinimumRate READ minimumRate)
    Q_PROPERTY(double MaximumRate READ maximumRate)
    Q_PROPERTY(bool CanGoNext READ canGoNext NOTIFY propertiesChanged)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious NOTIFY propertiesChanged)
    Q_PROPERTY(bool CanPlay READ canPlay NOTIFY propertiesChanged)
    Q_PROPERTY(bool CanPause READ canPause NOTIFY propertiesChanged)
    Q_PROPERTY(bool CanSeek READ canSeek NOTIFY propertiesChanged)
    Q_PROPERTY(bool CanControl READ canControl NOTIFY propertiesChanged)
public:
    MprisPlayerAdaptor(QObject *parent, SmcLinuxBackend *backend);

    QString playbackStatus() const;
    QString loopStatus() const { return QStringLiteral("None"); }
    double rate() const { return 1.0; }
    bool shuffle() const { return false; }
    QVariantMap metadata() const;
    qlonglong position() const;
    double volume() const;
    void setVolume(double value);
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;
    bool canControl() const { return true; }

    // 非 slot：只给后端用，不导出到 D-Bus（导出的是 propertiesChanged 信号本身）。
    void notifyPropertiesChanged() { emit propertiesChanged(); }

public slots:
    void Next();
    void Previous();
    void Pause();
    void Play();
    void PlayPause();
    void Stop();
    void Seek(qlonglong offset);
    void SetPosition(const QDBusObjectPath &trackId, qlonglong position);
    void OpenUri(const QString &uri);

signals:
    void propertiesChanged();
    void seeked(qlonglong position);

private:
    SmcLinuxBackend *m_backend = nullptr;
};

class SmcLinuxBackend : public SmcBackend
{
public:
    ~SmcLinuxBackend() override
    {
        detach();
        if (m_probeConnected) {
            QDBusConnection::disconnectFromBus(QString::fromLatin1(kProbeConnection));
            m_probeConnected = false;
        }
    }

    QString name() const override { return QStringLiteral("linux-mpris"); }

    bool attach(quintptr) override
    {
        if (!QDBusConnection::sessionBus().isConnected()) {
            m_error = QStringLiteral("session bus 连不上（DBUS_SESSION_BUS_ADDRESS 缺失？）");
            return false;
        }
        if (m_object) {
            m_attached = true;
            m_error.clear();
            return true;
        }

        // 一个导出对象挂两个 adaptor：org.mpris.MediaPlayer2 与 ...Player 必须在
        // 同一路径 /org/mpris/MediaPlayer2 上，这是规范写死的。
        m_object = new QObject;
        new MprisRootAdaptor(m_object);
        m_player = new MprisPlayerAdaptor(m_object, this);

        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.registerObject(QString::fromLatin1(kPath), m_object,
                                QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties
                                    | QDBusConnection::ExportAllSignals)) {
            m_error = QStringLiteral("registerObject 失败：%1").arg(bus.lastError().message());
            delete m_object;
            m_object = nullptr;
            m_player = nullptr;
            return false;
        }
        if (!bus.registerService(QString::fromLatin1(kService))) {
            m_error = QStringLiteral("registerService 失败：%1").arg(bus.lastError().message());
            bus.unregisterObject(QString::fromLatin1(kPath));
            delete m_object;
            m_object = nullptr;
            m_player = nullptr;
            return false;
        }
        m_attached = true;
        m_error.clear();
        return true;
    }

    void detach() override
    {
        if (!m_object)
            return;
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterService(QString::fromLatin1(kService));
        bus.unregisterObject(QString::fromLatin1(kPath));
        // adaptor 是 m_object 的子对象，删父即释放。
        delete m_object;
        m_object = nullptr;
        m_player = nullptr;
        m_attached = false;
    }

    void setEnabled(bool on) override
    {
        m_enabled = on;
        if (on) {
            if (!m_object)
                attach(0);
        } else {
            detach();
        }
    }

    void apply(const SmcSnapshot &snapshot) override
    {
        const bool changed = last.title != snapshot.title || last.subtitle != snapshot.subtitle
            || last.state != snapshot.state || last.canNext != snapshot.canNext
            || last.canPrev != snapshot.canPrev || !qFuzzyCompare(last.volume, snapshot.volume)
            || (last.title.isEmpty() != snapshot.title.isEmpty());
        last = snapshot;
        if (changed && m_player)
            m_player->notifyPropertiesChanged();
    }

    QString lastError() const override { return m_error; }

    // 诊断：adaptor 的 Q_CLASSINFO 与实际导出到总线上的接口列表。
    // 上一轮 CI 上报「No such interface 'org.mpris.MediaPlayer2.Player'」，
    // 只凭这句话分不清是 adaptor 没挂上、classinfo 丢了还是总线那边没这个节点。
    QString diagnostics() const override
    {
        QStringList parts;
        if (!m_object) {
            parts << QStringLiteral("object=null");
            return parts.join(QStringLiteral(" | "));
        }
        const auto adaptors = m_object->findChildren<QDBusAbstractAdaptor *>();
        QStringList declared;
        for (const QDBusAbstractAdaptor *adaptor : adaptors) {
            const QMetaObject *mo = adaptor->metaObject();
            const int idx = mo->indexOfClassInfo("D-Bus Interface");
            declared << QStringLiteral("%1=%2")
                            .arg(QString::fromLatin1(mo->className()),
                                 idx >= 0 ? QString::fromLatin1(mo->classInfo(idx).value())
                                          : QStringLiteral("<无 classinfo>"));
        }
        parts << QStringLiteral("adaptors=%1[%2]")
                     .arg(adaptors.size())
                     .arg(declared.join(QStringLiteral(", ")));
        if (ensureProbeConnection()) {
            QDBusMessage message = QDBusMessage::createMethodCall(
                QString::fromLatin1(kService), QString::fromLatin1(kPath),
                QStringLiteral("org.freedesktop.DBus.Introspectable"),
                QStringLiteral("Introspect"));
            const QDBusMessage reply = m_probe.call(message, QDBus::BlockWithGui, 5000);
            if (reply.type() == QDBusMessage::ReplyMessage) {
                const QString xml = reply.arguments().value(0).toString();
                QStringList ifaces;
                const QRegularExpression re(QStringLiteral("<interface name=\"([^\"]+)\""));
                auto it = re.globalMatch(xml);
                while (it.hasNext())
                    ifaces << it.next().captured(1);
                parts << QStringLiteral("bus=[%1]").arg(ifaces.join(QStringLiteral(", ")));
            } else {
                parts << QStringLiteral("introspect 失败：%1 %2")
                             .arg(reply.errorName(), reply.errorMessage());
            }
        } else {
            parts << QStringLiteral("probe 连接不可用");
        }
        return parts.join(QStringLiteral(" | "));
    }

    bool dispatchSystemButton(const QString &button) override
    {
        QString method;
        if (button == QLatin1String("play"))
            method = QStringLiteral("Play");
        else if (button == QLatin1String("pause"))
            method = QStringLiteral("Pause");
        else if (button == QLatin1String("playPause"))
            method = QStringLiteral("PlayPause");
        else if (button == QLatin1String("stop"))
            method = QStringLiteral("Stop");
        else if (button == QLatin1String("next"))
            method = QStringLiteral("Next");
        else if (button == QLatin1String("previous"))
            method = QStringLiteral("Previous");
        else
            return false;

        if (!ensureProbeConnection())
            return false;
        // 真的走一遍总线：第二条连接 → dbus-daemon → 本进程服务。
        // 用 BlockWithGui（内部跑嵌套事件循环）而不是 asyncCall：同步拿到回复，
        // 方法名写错/接口没导出这类问题能当场报错，而不是静默返回成功。
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kService), QString::fromLatin1(kPath),
            QString::fromLatin1(kPlayerIface), method);
        const QDBusMessage reply = m_probe.call(message, QDBus::BlockWithGui, 5000);
        if (reply.type() != QDBusMessage::ReplyMessage) {
            m_error = QStringLiteral("%1 调用失败：%2 %3")
                          .arg(method, reply.errorName(), reply.errorMessage());
            return false;
        }
        m_error.clear();
        return true;
    }

    SystemMediaControls::Readback readback(bool systemSide, int timeoutMs) const override
    {
        SystemMediaControls::Readback rb;
        rb.source = QStringLiteral("self");
        if (!systemSide) {
            rb.enabled = m_enabled;
            rb.playbackStatus = selfStatusName(last);
            rb.title = last.title;
            rb.subtitle = last.subtitle;
            rb.positionSec = last.position;
            rb.durationSec = last.duration;
            rb.canPlay = m_enabled && !last.title.isEmpty();
            rb.canPause = rb.canPlay;
            rb.canStop = rb.canPlay;
            rb.canNext = m_enabled && last.canNext;
            rb.canPrev = m_enabled && last.canPrev;
            return rb;
        }

        // 系统侧视角：另开一条总线连接去问自己的服务。比读本地字段硬得多——
        // 注册错路径、服务没起来、属性类型不对，这里都会直接读到错。
        rb.source = QStringLiteral("bus");
        if (!ensureProbeConnection()) {
            rb.error = QStringLiteral("连不上 session bus 的第二条连接");
            return rb;
        }
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kService), QString::fromLatin1(kPath),
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
        message << QString::fromLatin1(kPlayerIface);
        const QDBusMessage reply = m_probe.call(message, QDBus::BlockWithGui, timeoutMs);
        if (reply.type() != QDBusMessage::ReplyMessage) {
            rb.error = reply.errorName().isEmpty()
                ? QStringLiteral("D-Bus 调用没有回复（%1）").arg(reply.errorMessage())
                : QStringLiteral("%1：%2").arg(reply.errorName(), reply.errorMessage());
            return rb;
        }
        const QVariantMap props = dbusMap(reply.arguments().value(0));
        // MPRIS 规范里 PlaybackStatus 是 Playing/Paused/Stopped；对外统一小写，和
        // Windows/macOS 的 readback 口径一致（探针同一份断言，不该按平台改期望值）。
        rb.playbackStatus = props.value(QStringLiteral("PlaybackStatus")).toString().toLower();
        rb.canPlay = props.value(QStringLiteral("CanPlay")).toBool();
        rb.canPause = props.value(QStringLiteral("CanPause")).toBool();
        rb.canStop = props.value(QStringLiteral("CanPlay")).toBool();
        rb.canNext = props.value(QStringLiteral("CanGoNext")).toBool();
        rb.canPrev = props.value(QStringLiteral("CanGoPrevious")).toBool();
        rb.positionSec = static_cast<double>(props.value(QStringLiteral("Position")).toLongLong()) / 1e6;
        const QVariantMap metadata = dbusMap(props.value(QStringLiteral("Metadata")));
        rb.title = metadata.value(QStringLiteral("xesam:title")).toString();
        const QVariant artist = metadata.value(QStringLiteral("xesam:artist"));
        rb.subtitle = dbusStringList(artist).join(QStringLiteral(", "));
        if (metadata.contains(QStringLiteral("mpris:length")))
            rb.durationSec = static_cast<double>(metadata.value(QStringLiteral("mpris:length")).toLongLong()) / 1e6;
        if (rb.title.isEmpty())
            rb.error = QStringLiteral("总线上的 Metadata 里没有 xesam:title（未在播或服务已注销）");
        return rb;
    }

    // 供 adaptor 读：
    const SmcSnapshot &snapshot() const { return last; }
    bool enabled() const { return m_enabled; }
    void requestButton(const QString &button)
    {
        if (!m_enabled)
            return;
        if (onButton)
            onButton(button);
    }
    void requestSeek(double seconds)
    {
        if (!m_enabled || m_player == nullptr)
            return;
        if (onSeek)
            onSeek(seconds);
        emit m_player->seeked(static_cast<qlonglong>(seconds * 1e6));
    }
    void requestVolume(double value)
    {
        if (!m_enabled)
            return;
        if (onVolume)
            onVolume(value);
    }
    void requestOpenUri(const QString &uri)
    {
        if (!m_enabled)
            return;
        if (onOpenUri)
            onOpenUri(uri);
    }
    QString trackId() const
    {
        if (last.title.isEmpty())
            return QString::fromLatin1(kNoTrack);
        const QByteArray digest = QCryptographicHash::hash(
            (last.title + QLatin1Char('|') + last.subtitle).toUtf8(), QCryptographicHash::Sha1);
        return QStringLiteral("/app/palune/track/%1").arg(QString::fromLatin1(digest.toHex()));
    }

public:
    static QString statusName(const SmcSnapshot &snapshot)
    {
        switch (snapshot.state) {
        case SystemMediaControls::State::Playing:
            return QStringLiteral("Playing");
        case SystemMediaControls::State::Paused:
            return QStringLiteral("Paused");
        default:
            return QStringLiteral("Stopped");
        }
    }

    // 对外 readback 用的小写状态（playing/paused/stopped），与 Windows/macOS 一致。
    static QString selfStatusName(const SmcSnapshot &snapshot)
    {
        return statusName(snapshot).toLower();
    }

    bool ensureProbeConnection() const
    {
        if (m_probeConnected)
            return true;
        m_probe = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                QString::fromLatin1(kProbeConnection));
        m_probeConnected = m_probe.isConnected();
        return m_probeConnected;
    }

    mutable QDBusConnection m_probe { QStringLiteral("palune-mpris-unset") };
    mutable bool m_probeConnected = false;
    QObject *m_object = nullptr;
    MprisPlayerAdaptor *m_player = nullptr;
    bool m_attached = false;
    bool m_enabled = true;
    SmcSnapshot last;
    QString m_error;
};

MprisPlayerAdaptor::MprisPlayerAdaptor(QObject *parent, SmcLinuxBackend *backend)
    : QDBusAbstractAdaptor(parent)
    , m_backend(backend)
{
}

QString MprisPlayerAdaptor::playbackStatus() const
{
    return SmcLinuxBackend::statusName(m_backend->snapshot());
}

QVariantMap MprisPlayerAdaptor::metadata() const
{
    const SmcSnapshot &snapshot = m_backend->snapshot();
    QVariantMap map;
    map.insert(QStringLiteral("mpris:trackid"),
               QVariant::fromValue(QDBusObjectPath(m_backend->trackId())));
    if (snapshot.title.isEmpty())
        return map;
    map.insert(QStringLiteral("xesam:title"), snapshot.title);
    // 副标题在 Windows 是 SMTC 的 Subtitle（"3 / 12"），这里落到 xesam:artist：
    // 面板只有「标题 + 副标题」两行可显示，语义位置对齐比字段名更重要。
    if (!snapshot.subtitle.isEmpty())
        map.insert(QStringLiteral("xesam:artist"), QStringList { snapshot.subtitle });
    if (snapshot.duration > 0.0)
        map.insert(QStringLiteral("mpris:length"),
                   static_cast<qlonglong>(snapshot.duration * 1e6));
    return map;
}

qlonglong MprisPlayerAdaptor::position() const
{
    return static_cast<qlonglong>(m_backend->snapshot().position * 1e6);
}

double MprisPlayerAdaptor::volume() const
{
    return m_backend->snapshot().volume;
}

void MprisPlayerAdaptor::setVolume(double value)
{
    m_backend->requestVolume(value);
}

bool MprisPlayerAdaptor::canGoNext() const
{
    return m_backend->enabled() && m_backend->snapshot().canNext;
}

bool MprisPlayerAdaptor::canGoPrevious() const
{
    return m_backend->enabled() && m_backend->snapshot().canPrev;
}

bool MprisPlayerAdaptor::canPlay() const
{
    return m_backend->enabled() && !m_backend->snapshot().title.isEmpty();
}

bool MprisPlayerAdaptor::canPause() const
{
    return canPlay();
}

bool MprisPlayerAdaptor::canSeek() const
{
    return m_backend->enabled() && m_backend->snapshot().duration > 0.0;
}

void MprisPlayerAdaptor::Next()
{
    m_backend->requestButton(QStringLiteral("next"));
}

void MprisPlayerAdaptor::Previous()
{
    m_backend->requestButton(QStringLiteral("previous"));
}

void MprisPlayerAdaptor::Pause()
{
    m_backend->requestButton(QStringLiteral("pause"));
}

void MprisPlayerAdaptor::Play()
{
    m_backend->requestButton(QStringLiteral("play"));
}

void MprisPlayerAdaptor::PlayPause()
{
    m_backend->requestButton(QStringLiteral("playPause"));
}

void MprisPlayerAdaptor::Stop()
{
    m_backend->requestButton(QStringLiteral("stop"));
}

void MprisPlayerAdaptor::Seek(qlonglong offset)
{
    m_backend->requestSeek(m_backend->snapshot().position
                           + static_cast<double>(offset) / 1e6);
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &trackId, qlonglong position)
{
    // 规范：trackId 不是当前曲目就直接忽略（面板里拖着拖着换了集，迟到的 SetPosition
    // 不能把新曲目跳走）。
    if (trackId.path() != m_backend->trackId())
        return;
    m_backend->requestSeek(static_cast<double>(position) / 1e6);
}

void MprisPlayerAdaptor::OpenUri(const QString &uri)
{
    m_backend->requestOpenUri(uri);
}

bool smcBackendAvailable()
{
    return QDBusConnection::sessionBus().isConnected();
}

SmcBackend *createSmcBackend()
{
    if (!QDBusConnection::sessionBus().isConnected())
        return nullptr;
    return new SmcLinuxBackend;
}

} // namespace palune

#include "SystemMediaControls_linux.moc"

#endif // PALUNE_HAVE_QTDBUS

#endif // __linux__