#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <functional>
#include <map>

namespace palune {

// 动作注册表与键盘分发器。
// - 每套主题的控件只声明 actionId，键位由这里统一绑定；
// - 默认键位按平台给出（macOS 把 Ctrl 换成 Meta），启动时检测冲突，默认冲突必须为 0；
// - dispatch 走 WindowController::action，QML 不直接调用播放器。
class ActionRegistry : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count CONSTANT)

public:
    struct Action {
        QString id;
        QString zh;
        QString en;
        QString group;
        QString scope;   // global | window | ui
        QString keys;    // 默认键位（Ctrl 写法，macOS 自动替换为 Meta）
        int rank = 0;    // 命令面板空查询时的排位（1 起，0 = 只靠搜索进入）
    };

    using Invoker = std::function<void(const QString &id, const QVariant &value)>;

    // 键位预设：给从别的播放器迁过来的用户一条「一次点完」的路。
    // 只登记与该播放器习惯不同、且在 Palune 里确认不撞键的动作；其余动作保持默认，
    // 因此预设不追求「全量复刻」，追求「换过来第一小时不用查键位」。
    struct KeyPreset {
        QString id;
        QString zh;
        QString en;
        QString note;                        // 设置页一行说明（覆盖了几项、哪些键没跟）
        QVector<QPair<QString, QString>> keys; // actionId → 键位（Ctrl 写法）
    };
    static const QVector<KeyPreset> &presetTable();

    explicit ActionRegistry(QObject *parent = nullptr);

    void setInvoker(Invoker invoker) { m_invoker = std::move(invoker); }

    int count() const;
    static const QVector<Action> &actionTable();

    Q_INVOKABLE QVariantList actions() const;
    Q_INVOKABLE QVariantList conflicts() const;
    Q_INVOKABLE QString keysFor(const QString &id, const QString &platform) const;
    Q_INVOKABLE QString actionForKey(int key, int modifiers,
                                     const QString &platform = currentPlatform()) const;
    Q_INVOKABLE bool handleKey(int key, int modifiers);
    Q_INVOKABLE bool dispatch(const QString &id, const QVariant &value = QVariant());
    Q_INVOKABLE bool has(const QString &id) const;
    // 设置页改键：overrides 里存在某 id 即覆盖默认键位，空串表示解绑。
    void setOverrides(const QVariantMap &overrides);
    // 当前生效键位（含用户覆盖）。
    QString effectiveKeyFor(const QString &id, const QString &platform) const;
    // 键盘事件 → 键位字符串（"Ctrl+O" / "Escape" / ""）。
    Q_INVOKABLE QString specForKey(int key, int modifiers) const;
    Q_INVOKABLE QString defaultKeyFor(const QString &id,
                                      const QString &platform = currentPlatform()) const;

    static QString currentPlatform(); // windows | macos | linux
    // 默认键位与预设统一用 Ctrl 书写，绑定/写入前按平台换算（macOS 的等价键是 Command）。
    static QString platformKeySpec(const QString &keys, const QString &platform = currentPlatform());
    static QString keyToken(int key); // 键码 → "A"/"Space"/"F11" 等
    static bool parseKeySpec(const QString &spec, int *key, int *modifiers);

signals:
    void dispatched(const QString &id, const QVariant &value);

private:
    void buildBindings();

    Invoker m_invoker;
    QVariantMap m_overrides;
    std::map<QString, std::map<QString, QString>> m_bindings; // platform -> keySpec -> actionId
};

} // namespace palune
