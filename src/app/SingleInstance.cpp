#include "app/SingleInstance.h"

#include "diag/Log.h"

#include <QAbstractSocket>
#include <QCryptographicHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSharedMemory>
#include <QVariant>

#include <functional>

namespace palune {

namespace {

// 读取一次连接内容并向上转交；同一条连接只处理一次。读到载荷后回执一个字节，
// 让第二实例确认「主实例已收下」再断开——只 flush 不等回执会在断开时丢掉载荷。
bool consume(QLocalSocket *socket, const std::function<void(const QString &)> &emitPayload)
{
    if (socket->property("paluneConsumed").toBool())
        return false;
    const QByteArray data = socket->readAll();
    if (data.isEmpty())
        return false;
    socket->setProperty("paluneConsumed", true);
    emitPayload(QString::fromUtf8(data));
    socket->write("1");
    socket->flush();
    return true;
}

} // namespace

SingleInstanceGuard::SingleInstanceGuard(QObject *parent)
    : QObject(parent)
{
}

SingleInstanceGuard::~SingleInstanceGuard()
{
    if (m_server) {
        m_server->close();
        m_server = nullptr;
    }
}

QString SingleInstanceGuard::keyForConfigDir(const QString &configDir)
{
    // 命名对象全局可见；用配置目录的摘要隔离开发/测试/多用户配置。
    const QByteArray digest =
        QCryptographicHash::hash(configDir.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
    return QStringLiteral("palune-instance-") + QString::fromLatin1(digest);
}

bool SingleInstanceGuard::tryListen(const QString &key)
{
    if (!m_shared)
        m_shared = new QSharedMemory(key, this);

    // QLocalServer 在 Windows 上允许同名多实例（命名管道可并存），不能当锁用。
    // 用 QSharedMemory 做跨进程互斥：创建成功才是主实例。
    if (!m_shared->create(1)) {
        if (m_shared->error() != QSharedMemory::AlreadyExists) {
            Log::warn(QStringLiteral("单实例锁创建失败：%1（%2）").arg(key, m_shared->errorString()));
            return false;
        }
        // 已存在：先确认主实例还活着（能连上它的转发通道）。
        if (forward(key, QString(), 300)) {
            Log::info(QStringLiteral("已有实例持有单实例锁：%1").arg(key));
            return false;
        }
        // 连不上说明是上次崩溃留下的共享内存段：清掉后重抢一次。
        Log::warn(QStringLiteral("清理失效的单实例锁：%1").arg(key));
        m_shared->attach();
        m_shared->detach();
        if (!m_shared->create(1)) {
            Log::warn(QStringLiteral("单实例锁重抢失败：%1（%2）").arg(key, m_shared->errorString()));
            return false;
        }
    }

    if (!m_server) {
        m_server = new QLocalServer(this);
        m_server->setSocketOptions(QLocalServer::UserAccessOption);
        connect(m_server, &QLocalServer::newConnection, this,
                &SingleInstanceGuard::handleNewConnection);
    }
    if (!m_server->listen(key)) {
        // 锁已拿到，单实例仍然成立；只是接收不到后续转发。先清同名残留管道再试一次。
        QLocalServer::removeServer(key);
        if (!m_server->listen(key))
            Log::warn(QStringLiteral("单实例转发通道监听失败：%1（%2）")
                          .arg(key, m_server->errorString()));
    }
    return true;
}

bool SingleInstanceGuard::forward(const QString &key, const QString &payload, int timeoutMs)
{
    QLocalSocket socket;
    socket.connectToServer(key);
    if (!socket.waitForConnected(timeoutMs))
        return false;

    socket.write(payload.toUtf8());
    socket.flush();
    // 空载荷只表示「激活已有窗口」，连接成功即可；有载荷则等主实例读到后的回执。
    const bool acked = payload.isEmpty() || socket.waitForReadyRead(timeoutMs);
    socket.disconnectFromServer();
    if (socket.state() != QLocalSocket::UnconnectedState)
        socket.waitForDisconnected(timeoutMs);
    return acked;
}

void SingleInstanceGuard::handleNewConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        const auto emitPayload = [this](const QString &payload) {
            if (!payload.isEmpty())
                emit openRequested(payload);
        };
        connect(socket, &QLocalSocket::readyRead, this,
                [socket, emitPayload]() { consume(socket, emitPayload); });
        connect(socket, &QLocalSocket::disconnected, this, [socket, emitPayload]() {
            consume(socket, emitPayload);
            socket->deleteLater();
        });
        // 第二实例写完即断开：等到主实例 accept 这条连接时，数据可能已经全部到达、
        // readyRead 也已经发过。连接信号后立刻主动排空一次，避免漏掉。
        consume(socket, emitPayload);
        if (socket->state() == QLocalSocket::UnconnectedState) {
            consume(socket, emitPayload);
            socket->deleteLater();
        }
    }
}

} // namespace palune
