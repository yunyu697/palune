// Linux 后端：MPRIS2（D-Bus 服务 org.mpris.MediaPlayer2.palune）。
//
// 为什么是 MPRIS：Linux 桌面的媒体键、锁屏部件、KDE/GNOME 媒体面板、蓝牙耳机按键
// 以及 playerctl 全部只认 MPRIS 服务。没有它，这些入口要么什么都不投，要么投给
// 别的播放器；用 X11 全局热键抢键在 Wayland 上直接不成立。
//
// 为什么不用 QDBusAbstractAdaptor：CI 上实测 adaptor 都挂上了（findChildren 拿到 2 个），
// 但总线 introspection 里只有 Properties/Introspectable/Peer 三个标准接口——adaptor 的
// 接口根本没导出，调用方拿到 UnknownInterface。改成 QDBusVirtualObject：接口、方法、
// 属性、信号全部自己声明与分发，导不导出不再取决于框架的隐式规则。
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
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QMetaObject>
#include <QStringList>
#include <QVariantMap>

namespace palune {
namespace {

constexpr const char *kService = "org.mpris.MediaPlayer2.palune";
constexpr const char *kPath = "/org/mpris/MediaPlayer2";
constexpr const char *kRootIface = "org.mpris.MediaPlayer2";
constexpr const char *kPlayerIface = "org.mpris.MediaPlayer2.Player";
constexpr const char *kPropsIface = "org.freedesktop.DBus.Properties";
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

// `v` 参数（Properties.Set 的第三个参数、Properties.Get 的回复）外面包着一层 variant。
QVariant unwrapVariant(const QVariant &value)
{
    if (value.metaType().id() == qMetaTypeId<QDBusVariant>())
        return value.value<QDBusVariant>().variant();
    return value;
}

} // namespace

class SmcLinuxBackend;

// MPRIS 节点：接口、方法、属性、信号全部显式声明与分发。
class MprisNode : public QDBusVirtualObject
{
public:
    explicit MprisNode(SmcLinuxBackend *backend)
        : m_backend(backend)
    {
    }

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    // 只在元数据/状态/capability 变化时调用；Position 不刷。
    void notifyPropertiesChanged(const QStringList &names);

private:
    bool handleProperties(const QDBusMessage &message, const QDBusConnection &connection);
    QVariantMap rootProperties() const;
    QVariantMap playerProperties() const;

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

        m_object = new MprisNode(this);

        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.registerVirtualObject(QString::fromLatin1(kPath), m_object,
                                       QDBusConnection::SingleNode)) {
            m_error = QStringLiteral("registerVirtualObject 失败：%1").arg(bus.lastError().message());
            delete m_object;
            m_object = nullptr;
            return false;
        }
        if (!bus.registerService(QString::fromLatin1(kService))) {
            m_error = QStringLiteral("registerService 失败：%1").arg(bus.lastError().message());
            bus.unregisterObject(QString::fromLatin1(kPath));
            delete m_object;
            m_object = nullptr;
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
        delete m_object;
        m_object = nullptr;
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
        const bool metadataChanged = last.title != snapshot.title
            || last.subtitle != snapshot.subtitle;
        const bool stateChanged = last.state != snapshot.state;
        const bool capsChanged = last.canNext != snapshot.canNext
            || last.canPrev != snapshot.canPrev;
        const bool volumeChanged = !qFuzzyCompare(last.volume + 1.0, snapshot.volume + 1.0);
        last = snapshot;
        if (!m_object)
            return;
        QStringList changed;
        if (stateChanged)
            changed << QStringLiteral("PlaybackStatus");
        if (metadataChanged) {
            changed << QStringLiteral("Metadata");
            changed << QStringLiteral("CanPlay") << QStringLiteral("CanPause")
                    << QStringLiteral("CanSeek");
        }
        if (capsChanged)
            changed << QStringLiteral("CanGoNext") << QStringLiteral("CanGoPrevious");
        if (volumeChanged)
            changed << QStringLiteral("Volume");
        if (!changed.isEmpty())
            m_object->notifyPropertiesChanged(changed);
    }

    QString lastError() const override { return m_error; }

    // 诊断：adaptor 时代的「接口没导出」已经踩过，这里把总线上真实存在的接口列出来，
    // 探针把它写进报告——下次再出问题，一眼能看出是节点没注册还是接口没声明。
    QString diagnostics() const override
    {
        QStringList parts;
        if (!m_object) {
            parts << QStringLiteral("object=null");
            return parts.join(QStringLiteral(" | "));
        }
        if (!ensureProbeConnection()) {
            parts << QStringLiteral("probe 连接不可用");
            return parts.join(QStringLiteral(" | "));
        }
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kService), QString::fromLatin1(kPath),
            QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect"));
        const QDBusMessage reply = m_probe.call(message, QDBus::BlockWithGui, 5000);
        if (reply.type() != QDBusMessage::ReplyMessage) {
            parts << QStringLiteral("introspect 失败：%1 %2")
                         .arg(reply.errorName(), reply.errorMessage());
            return parts.join(QStringLiteral(" | "));
        }
        const QString xml = reply.arguments().value(0).toString();
        QStringList ifaces;
        const QString marker = QStringLiteral("<interface name=\"");
        int at = 0;
        while ((at = xml.indexOf(marker, at)) >= 0) {
            at += marker.size();
            const int end = xml.indexOf(QLatin1Char('"'), at);
            if (end < 0)
                break;
            ifaces << xml.mid(at, end - at);
            at = end;
        }
        parts << QStringLiteral("bus=[%1]").arg(ifaces.join(QStringLiteral(", ")));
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
            QString::fromLatin1(kPropsIface), QStringLiteral("GetAll"));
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

    // 供节点读：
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
        if (!m_enabled)
            return;
        if (onSeek)
            onSeek(seconds);
        QDBusMessage sig = QDBusMessage::createSignal(
            QString::fromLatin1(kPath), QString::fromLatin1(kPlayerIface),
            QStringLiteral("Seeked"));
        sig << static_cast<qlonglong>(seconds * 1e6);
        QDBusConnection::sessionBus().send(sig);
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
    MprisNode *m_object = nullptr;
    bool m_attached = false;
    bool m_enabled = true;
    SmcSnapshot last;
    QString m_error;
};

// ---- MprisNode ----

QString MprisNode::introspect(const QString &) const
{
    // 声明就是契约：这里列出什么，总线上就能被调用什么。
    return QStringLiteral(
        "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\"\n"
        " \"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\">\n"
        "<node>\n"
        "  <interface name=\"org.mpris.MediaPlayer2\">\n"
        "    <method name=\"Raise\"/>\n"
        "    <method name=\"Quit\"/>\n"
        "    <property name=\"CanQuit\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanRaise\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"HasTrackList\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"Identity\" type=\"s\" access=\"read\"/>\n"
        "    <property name=\"DesktopEntry\" type=\"s\" access=\"read\"/>\n"
        "    <property name=\"SupportedUriSchemes\" type=\"as\" access=\"read\"/>\n"
        "    <property name=\"SupportedMimeTypes\" type=\"as\" access=\"read\"/>\n"
        "  </interface>\n"
        "  <interface name=\"org.mpris.MediaPlayer2.Player\">\n"
        "    <method name=\"Next\"/>\n"
        "    <method name=\"Previous\"/>\n"
        "    <method name=\"Pause\"/>\n"
        "    <method name=\"PlayPause\"/>\n"
        "    <method name=\"Stop\"/>\n"
        "    <method name=\"Play\"/>\n"
        "    <method name=\"Seek\"><arg name=\"Offset\" type=\"x\" direction=\"in\"/></method>\n"
        "    <method name=\"SetPosition\">\n"
        "      <arg name=\"TrackId\" type=\"o\" direction=\"in\"/>\n"
        "      <arg name=\"Position\" type=\"x\" direction=\"in\"/>\n"
        "    </method>\n"
        "    <method name=\"OpenUri\"><arg name=\"Uri\" type=\"s\" direction=\"in\"/></method>\n"
        "    <signal name=\"Seeked\"><arg name=\"Position\" type=\"x\"/></signal>\n"
        "    <property name=\"PlaybackStatus\" type=\"s\" access=\"read\"/>\n"
        "    <property name=\"LoopStatus\" type=\"s\" access=\"readwrite\"/>\n"
        "    <property name=\"Rate\" type=\"d\" access=\"readwrite\"/>\n"
        "    <property name=\"Shuffle\" type=\"b\" access=\"readwrite\"/>\n"
        "    <property name=\"Metadata\" type=\"a{sv}\" access=\"read\"/>\n"
        "    <property name=\"Volume\" type=\"d\" access=\"readwrite\"/>\n"
        "    <property name=\"Position\" type=\"x\" access=\"read\"/>\n"
        "    <property name=\"MinimumRate\" type=\"d\" access=\"read\"/>\n"
        "    <property name=\"MaximumRate\" type=\"d\" access=\"read\"/>\n"
        "    <property name=\"CanGoNext\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanGoPrevious\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanPlay\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanPause\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanSeek\" type=\"b\" access=\"read\"/>\n"
        "    <property name=\"CanControl\" type=\"b\" access=\"read\"/>\n"
        "  </interface>\n"
        "</node>\n");
}

QVariantMap MprisNode::rootProperties() const
{
    // CanQuit/CanRaise 都是 false：面板上的「退出」「窗口前置」我们还没有可靠落点，
    // 宁可如实报不支持，也不做一个点了没反应的假按钮。
    QVariantMap map;
    map.insert(QStringLiteral("CanQuit"), false);
    map.insert(QStringLiteral("CanRaise"), false);
    map.insert(QStringLiteral("HasTrackList"), false);
    map.insert(QStringLiteral("Identity"), QStringLiteral("Palune"));
    map.insert(QStringLiteral("DesktopEntry"), QStringLiteral("palune"));
    map.insert(QStringLiteral("SupportedUriSchemes"), QStringList { QStringLiteral("file") });
    map.insert(QStringLiteral("SupportedMimeTypes"), QStringList {});
    return map;
}

QVariantMap MprisNode::playerProperties() const
{
    const SmcSnapshot &snapshot = m_backend->snapshot();
    const bool enabled = m_backend->enabled();
    const bool hasTrack = enabled && !snapshot.title.isEmpty();

    QVariantMap metadata;
    metadata.insert(QStringLiteral("mpris:trackid"),
                    QVariant::fromValue(QDBusObjectPath(m_backend->trackId())));
    if (!snapshot.title.isEmpty()) {
        metadata.insert(QStringLiteral("xesam:title"), snapshot.title);
        // 副标题在 Windows 是 SMTC 的 Subtitle（"3 / 12"），这里落到 xesam:artist：
        // 面板只有「标题 + 副标题」两行可显示，语义位置对齐比字段名更重要。
        if (!snapshot.subtitle.isEmpty())
            metadata.insert(QStringLiteral("xesam:artist"), QStringList { snapshot.subtitle });
        if (snapshot.duration > 0.0)
            metadata.insert(QStringLiteral("mpris:length"),
                            static_cast<qlonglong>(snapshot.duration * 1e6));
    }

    QVariantMap map;
    map.insert(QStringLiteral("PlaybackStatus"),
               SmcLinuxBackend::statusName(snapshot));
    map.insert(QStringLiteral("LoopStatus"), QStringLiteral("None"));
    map.insert(QStringLiteral("Rate"), 1.0);
    map.insert(QStringLiteral("Shuffle"), false);
    map.insert(QStringLiteral("Metadata"), metadata);
    map.insert(QStringLiteral("Volume"), snapshot.volume);
    map.insert(QStringLiteral("Position"), static_cast<qlonglong>(snapshot.position * 1e6));
    map.insert(QStringLiteral("MinimumRate"), 1.0);
    map.insert(QStringLiteral("MaximumRate"), 1.0);
    map.insert(QStringLiteral("CanGoNext"), enabled && snapshot.canNext);
    map.insert(QStringLiteral("CanGoPrevious"), enabled && snapshot.canPrev);
    map.insert(QStringLiteral("CanPlay"), hasTrack);
    map.insert(QStringLiteral("CanPause"), hasTrack);
    map.insert(QStringLiteral("CanSeek"), hasTrack && snapshot.duration > 0.0);
    map.insert(QStringLiteral("CanControl"), true);
    return map;
}

void MprisNode::notifyPropertiesChanged(const QStringList &names)
{
    if (names.isEmpty())
        return;
    const QVariantMap all = playerProperties();
    QVariantMap changed;
    for (const QString &name : names) {
        if (all.contains(name))
            changed.insert(name, all.value(name));
    }
    if (changed.isEmpty())
        return;
    QDBusMessage sig = QDBusMessage::createSignal(
        QString::fromLatin1(kPath), QString::fromLatin1(kPropsIface),
        QStringLiteral("PropertiesChanged"));
    sig << QString::fromLatin1(kPlayerIface) << changed << QStringList {};
    QDBusConnection::sessionBus().send(sig);
}

bool MprisNode::handleProperties(const QDBusMessage &message, const QDBusConnection &connection)
{
    const QString member = message.member();
    const QString target = message.arguments().value(0).toString();

    if (member == QLatin1String("GetAll")) {
        if (target == QLatin1String(kRootIface)) {
            connection.send(message.createReply(QVariantList { rootProperties() }));
            return true;
        }
        if (target == QLatin1String(kPlayerIface)) {
            connection.send(message.createReply(QVariantList { playerProperties() }));
            return true;
        }
        connection.send(message.createErrorReply(
            QStringLiteral("org.freedesktop.DBus.Error.UnknownInterface"),
            QStringLiteral("No such interface '%1' at object path '%2'")
                .arg(target, QString::fromLatin1(kPath))));
        return true;
    }

    if (member == QLatin1String("Get")) {
        const QString name = message.arguments().value(1).toString();
        QVariantMap all;
        if (target == QLatin1String(kRootIface))
            all = rootProperties();
        else if (target == QLatin1String(kPlayerIface))
            all = playerProperties();
        if (!all.contains(name)) {
            connection.send(message.createErrorReply(
                QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                QStringLiteral("No such property '%1'").arg(name)));
            return true;
        }
        // Get 的回复签名是 v，必须包一层 variant。
        connection.send(message.createReply(
            QVariantList { QVariant::fromValue(QDBusVariant(all.value(name))) }));
        return true;
    }

    if (member == QLatin1String("Set")) {
        const QString name = message.arguments().value(1).toString();
        const QVariant value = unwrapVariant(message.arguments().value(2));
        if (target == QLatin1String(kPlayerIface) && name == QLatin1String("Volume")) {
            m_backend->requestVolume(value.toDouble());
            connection.send(message.createReply());
            return true;
        }
        connection.send(message.createErrorReply(
            QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"),
            QStringLiteral("Property '%1' is read-only").arg(name)));
        return true;
    }

    return false;
}

bool MprisNode::handleMessage(const QDBusMessage &message, const QDBusConnection &connection)
{
    if (message.type() != QDBusMessage::MethodCallMessage)
        return false;

    const QString iface = message.interface();
    const QString member = message.member();

    if (iface == QLatin1String(kPropsIface))
        return handleProperties(message, connection);

    if (iface == QLatin1String(kRootIface)) {
        if (member == QLatin1String("Raise") || member == QLatin1String("Quit")) {
            connection.send(message.createReply());
            return true;
        }
        return false;
    }

    if (iface != QLatin1String(kPlayerIface))
        return false;

    if (member == QLatin1String("Play"))
        m_backend->requestButton(QStringLiteral("play"));
    else if (member == QLatin1String("Pause"))
        m_backend->requestButton(QStringLiteral("pause"));
    else if (member == QLatin1String("PlayPause"))
        m_backend->requestButton(QStringLiteral("playPause"));
    else if (member == QLatin1String("Stop"))
        m_backend->requestButton(QStringLiteral("stop"));
    else if (member == QLatin1String("Next"))
        m_backend->requestButton(QStringLiteral("next"));
    else if (member == QLatin1String("Previous"))
        m_backend->requestButton(QStringLiteral("previous"));
    else if (member == QLatin1String("Seek")) {
        const double offset = static_cast<double>(message.arguments().value(0).toLongLong()) / 1e6;
        m_backend->requestSeek(m_backend->snapshot().position + offset);
    } else if (member == QLatin1String("SetPosition")) {
        qlonglong position = 0;
        QString track;
        const QVariant trackArg = message.arguments().value(0);
        if (trackArg.metaType().id() == qMetaTypeId<QDBusObjectPath>())
            track = trackArg.value<QDBusObjectPath>().path();
        else
            track = trackArg.toString();
        position = message.arguments().value(1).toLongLong();
        // 规范：trackId 不是当前曲目就直接忽略（面板里拖着拖着换了集，迟到的 SetPosition
        // 不能把新曲目跳走）。
        if (track != m_backend->trackId()) {
            connection.send(message.createReply());
            return true;
        }
        m_backend->requestSeek(static_cast<double>(position) / 1e6);
    } else if (member == QLatin1String("OpenUri")) {
        m_backend->requestOpenUri(message.arguments().value(0).toString());
    } else {
        return false;
    }

    connection.send(message.createReply());
    return true;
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

#endif // PALUNE_HAVE_QTDBUS

#endif // __linux__