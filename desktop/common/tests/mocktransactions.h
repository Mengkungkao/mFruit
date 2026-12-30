// For the tests: a stand-in for PackageKit's side of a transaction, on a bus
// of the test's own (DBUS_SYSTEM_BUS_ADDRESS), in this process. It makes
// transactions, answers for their properties, says what a test wants said
// and ends them. What the methods do is its heirs': MockPackageKit in
// Settings' tests, MockPackages in mFruit Store's.
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QMap>
#include <QStringList>
#include <QVariantMap>

class MockTransactions : public QDBusVirtualObject
{
    Q_OBJECT

public:
    explicit MockTransactions(QObject *parent = nullptr);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();

    // What a method does from now on: fails so, or (code 0) works again.
    Q_INVOKABLE void fail(const QString &method, uint code, const QString &details = {});
    // The next transaction of a method waits for the calls below.
    Q_INVOKABLE void hold(const QString &method) { m_held << method; }
    Q_INVOKABLE bool holding() const { return !m_holding.isEmpty(); }
    // The one that waits: what it is doing (PackageKit's status and percent),
    // and on which package.
    Q_INVOKABLE void step(uint status, uint percentage, bool allowCancel, const QString &package = {});
    // It wants a restart, and it ends: works, or fails with a code.
    Q_INVOKABLE void requireRestart();
    Q_INVOKABLE void finish(uint code = 0, const QString &details = {});

    // What was asked, in order: the method, or what the heir makes of it, and
    // "Cancel".
    Q_INVOKABLE QStringList calls() const { return m_calls; }
    Q_INVOKABLE void clearCalls() { m_calls.clear(); }
    // Someone tried to give a hint: mfruitos-system's rule for the system bus
    // lets nobody but root do that.
    Q_INVOKABLE bool hinted() const { return m_hinted; }

protected:
    struct Package {
        uint info;
        QString id;
        QString summary;
    };

    static QString id(const QString &name, const QString &version);
    // No calls, nothing that fails or waits.
    void resetTransactions();

    // A method was called: its name for calls(), fail() and hold(), with the
    // transaction's properties changed as the real one does; "" for one there
    // is not. The line for calls() goes in call.
    virtual QString called(const QDBusMessage &message, QVariantMap &properties, QString &call) = 0;
    // It works: the packages it lists, and what it changes.
    virtual void work(const QString &path, const QString &method) = 0;

    void emitPackage(const QString &path, const Package &package);
    void emitSignal(const QString &path, const QString &name, const QVariantList &arguments);
    // On the manager's object, such as InstalledChanged.
    void emitManagerSignal(const QString &name);
    void setProperties(const QString &path, const QVariantMap &properties);
    // A transaction made by someone else; one that holds waits for step().
    void addForeign(const QString &name, const QString &method, const QVariantMap &properties, bool holds);

private:
    void run(const QString &path, const QString &method);
    void end(QString path, const QString &method, uint code, const QString &details);
    void finished(QString path, uint exit);

    QDBusConnection m_bus;
    QHash<QString, QPair<uint, QString>> m_failures;
    QStringList m_held;
    QString m_holding;
    QString m_holdingMethod;
    QMap<QString, QVariantMap> m_transactions;
    QStringList m_calls;
    bool m_hinted = false;
    int m_next = 1;
};
