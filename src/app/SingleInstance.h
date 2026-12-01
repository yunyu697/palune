#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QSharedMemory;

namespace palune {

// 单实例守卫：同名 QLocalServer 监听成功即成为主实例；后来者把待打开路径转发给
// 主实例后退出，避免两个进程同时出声、同时写配置与日志。
class SingleInstanceGuard : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstanceGuard(QObject *parent = nullptr);
    ~SingleInstanceGuard() override;

    // 实例键由配置目录推导：PALUNE_CONFIG_DIR 不同的进程（测试/便携模式）互不干扰。
    static QString keyForConfigDir(const QString &configDir);

    // 尝试成为主实例并开始监听。已有主实例时返回 false。
    bool tryListen(const QString &key);

    // 向主实例转发一次打开请求；payload 为空表示只请求激活窗口。
    static bool forward(const QString &key, const QString &payload, int timeoutMs = 1500);

signals:
    void openRequested(const QString &payload);

private:
    void handleNewConnection();

    QLocalServer *m_server = nullptr;
    QSharedMemory *m_shared = nullptr;
};

} // namespace palune
