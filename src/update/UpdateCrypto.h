#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace palune {

// 更新签名校验（Ed25519）。
// 完整性不依赖下载通道：manifest 的 Ed25519 签名 + 安装包 SHA-256 双重校验。
// libsodium 以动态库方式加载（不静态链接）。
class UpdateCrypto
{
public:
    static bool verifyEd25519(const QByteArray &message,
                              const QByteArray &signature,
                              const QByteArray &publicKey,
                              QString *error);

    static bool verifyEd25519Base64(const QByteArray &message,
                                    const QByteArray &signatureBase64,
                                    const QByteArray &publicKey,
                                    QString *error);

    // 从资源读取公钥。支持一行一个十六进制 key（`#` 注释与空行忽略），也支持一行多个。
    static QList<QByteArray> publicKeysFromResource(const QString &resourcePath, QString *error);

    // 多公钥校验：任一把能验过就通过（线上换钥期间要同时信任新旧两把）。
    static bool verifyEd25519Base64Any(const QByteArray &message,
                                       const QByteArray &signatureBase64,
                                       const QList<QByteArray> &publicKeys,
                                       QString *error);

    // 解析公钥文本（供资源与单测共用）；坏条目跳过并在 error 里说明，不整份作废。
    static QList<QByteArray> parsePublicKeys(const QString &content, QString *error);

    static bool sodiumAvailable();
};

} // namespace palune
