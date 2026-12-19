#include "update/UpdateCrypto.h"

#include "diag/Log.h"

#include <QCoreApplication>
#include <QLibrary>
#include <QRegularExpression>
#include <QResource>

namespace palune {

namespace {

struct SodiumApi {
    QLibrary *library = nullptr;
    int (*sodiumInit)() = nullptr;
    int (*verifyDetached)(const unsigned char *, const unsigned char *,
                          unsigned long long, const unsigned char *) = nullptr;
    bool ready = false;
    QString error;
};

SodiumApi &api()
{
    static SodiumApi s;
    if (s.ready || !s.error.isEmpty())
        return s;

    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList names;
#if defined(Q_OS_WIN)
    names << appDir + QStringLiteral("/libsodium.dll") << QStringLiteral("libsodium");
#elif defined(Q_OS_MACOS)
    names << appDir + QStringLiteral("/libsodium.dylib") << QStringLiteral("libsodium");
#else
    names << appDir + QStringLiteral("/libsodium.so") << QStringLiteral("libsodium.so.26")
          << QStringLiteral("libsodium.so.23") << QStringLiteral("libsodium");
#endif

    for (const QString &name : names) {
        auto *lib = new QLibrary(name);
        if (!lib->load()) {
            delete lib;
            continue;
        }
        auto init = reinterpret_cast<int (*)()>(lib->resolve("sodium_init"));
        auto verify = reinterpret_cast<int (*)(const unsigned char *, const unsigned char *,
                                               unsigned long long, const unsigned char *)>(
            lib->resolve("crypto_sign_verify_detached"));
        if (!init || !verify) {
            delete lib;
            continue;
        }
        if (init() < 0) {
            delete lib;
            continue;
        }
        s.library = lib;
        s.sodiumInit = init;
        s.verifyDetached = verify;
        s.ready = true;
        Log::info(QStringLiteral("libsodium 已动态加载：%1").arg(lib->fileName()));
        return s;
    }
    s.error = QCoreApplication::translate("Palune", "未找到 libsodium 动态库，无法校验更新签名");
    Log::error(s.error);
    return s;
}

} // namespace

bool UpdateCrypto::sodiumAvailable()
{
    return api().ready;
}

bool UpdateCrypto::verifyEd25519(const QByteArray &message,
                                 const QByteArray &signature,
                                 const QByteArray &publicKey,
                                 QString *error)
{
    auto &s = api();
    if (!s.ready) {
        if (error) *error = s.error;
        return false;
    }
    if (signature.size() != 64 || publicKey.size() != 32) {
        if (error) *error = QCoreApplication::translate("Palune", "签名或公钥长度不合法");
        return false;
    }
    const int rc = s.verifyDetached(
        reinterpret_cast<const unsigned char *>(signature.constData()),
        reinterpret_cast<const unsigned char *>(message.constData()),
        static_cast<unsigned long long>(message.size()),
        reinterpret_cast<const unsigned char *>(publicKey.constData()));
    if (rc != 0) {
        if (error) *error = QCoreApplication::translate("Palune", "Ed25519 签名校验未通过");
        return false;
    }
    return true;
}

bool UpdateCrypto::verifyEd25519Base64(const QByteArray &message,
                                       const QByteArray &signatureBase64,
                                       const QByteArray &publicKey,
                                       QString *error)
{
    const QByteArray sig = QByteArray::fromBase64(signatureBase64.trimmed());
    return verifyEd25519(message, sig, publicKey, error);
}

bool UpdateCrypto::verifyEd25519Base64Any(const QByteArray &message,
                                          const QByteArray &signatureBase64,
                                          const QList<QByteArray> &publicKeys,
                                          QString *error)
{
    if (signatureBase64.isEmpty()) {
        if (error) *error = QCoreApplication::translate("Palune", "缺少签名");
        return false;
    }
    if (publicKeys.isEmpty()) {
        if (error) *error = QCoreApplication::translate("Palune", "内置更新公钥不可用");
        return false;
    }
    QString lastError;
    for (const QByteArray &key : publicKeys) {
        QString keyError;
        if (verifyEd25519Base64(message, signatureBase64, key, &keyError))
            return true;
        lastError = keyError;
    }
    if (error) {
        *error = publicKeys.size() > 1
                     ? QCoreApplication::translate("Palune",
                                                   "所有内置更新公钥都无法验证签名（已尝试 %1 个）：%2")
                           .arg(publicKeys.size())
                           .arg(lastError)
                     : lastError;
    }
    return false;
}

QList<QByteArray> UpdateCrypto::publicKeysFromResource(const QString &resourcePath, QString *error)
{
    QFile f(resourcePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QCoreApplication::translate("Palune", "无法读取内置公钥资源：%1").arg(resourcePath);
        return {};
    }
    return parsePublicKeys(QString::fromUtf8(f.readAll()), error);
}

QList<QByteArray> UpdateCrypto::parsePublicKeys(const QString &content, QString *error)
{
    QList<QByteArray> keys;
    const QStringList lines = content.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        // 兼容「一行多个 key（空格/逗号分隔）」与「一行一个」两种写法。
        for (const QString &token : line.split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                               Qt::SkipEmptyParts)) {
            const QByteArray key = QByteArray::fromHex(token.toLatin1());
            if (key.size() != 32) {
                // 坏行不整份作废：跳过并记下原因，别让一条脏行废掉整串信任链。
                if (error)
                    *error = QCoreApplication::translate(
                                 "Palune", "内置公钥条目不是 32 字节十六进制，已跳过：%1")
                                 .arg(token.left(16));
                continue;
            }
            if (!keys.contains(key))
                keys << key;
        }
    }
    return keys;
}

} // namespace palune
