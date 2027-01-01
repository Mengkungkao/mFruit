#include "mocktransactions.h"

#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.freedesktop.PackageKit"_s;
const QString managerPath = u"/org/freedesktop/PackageKit"_s;
const QString transactionInterface = u"org.freedesktop.PackageKit.Transaction"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;
constexpr uint loadingCache = 27;
constexpr uint waitingForLock = 30;
} // namespace

MockTransactions::MockTransactions(QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"), u"mockpackagekit"_s))
{
}

QString MockTransactions::introspect(const QString &) const
{
    return {};
}

bool MockTransactions::start()
{
    return m_bus.registerVirtualObject(u"/"_s, this, QDBusConnection::SubPath) && m_bus.registerService(service);
}

void MockTransactions::stop()
{
    m_bus.unregisterService(service);
    m_bus.unregisterObject(u"/"_s, QDBusConnection::UnregisterTree);
    m_transactions.clear();
    m_holding.clear();
}

void MockTransactions::resetTransactions()
{
    m_failures.clear();
    m_held.clear();
    m_holding.clear();
    m_transactions.clear();
    m_calls.clear();
    m_hinted = false;
}

QString MockTransactions::id(const QString &name, const QString &version)
{
    return name + u';' + version + u";arm64;test"_s;
}

void MockTransactions::fail(const QString &method, uint code, const QString &details)
{
    if (code == 0)
        m_failures.remove(method);
    else
        m_failures[method] = {code, details};
}

void MockTransactions::emitSignal(const QString &path, const QString &name, const QVariantList &arguments)
{
    QDBusMessage signal = QDBusMessage::createSignal(path, transactionInterface, name);
    signal.setArguments(arguments);
    m_bus.send(signal);
}

void MockTransactions::emitManagerSignal(const QString &name)
{
    m_bus.send(QDBusMessage::createSignal(managerPath, service, name));
}

void MockTransactions::emitPackage(const QString &path, const Package &package)
{
    emitSignal(path, u"Package"_s, {package.info, package.id, package.summary});
}

void MockTransactions::setProperties(const QString &path, const QVariantMap &properties)
{
    m_transactions[path].insert(properties);
    QDBusMessage signal = QDBusMessage::createSignal(path, propertiesInterface, u"PropertiesChanged"_s);
    signal.setArguments({transactionInterface, properties, QStringList()});
    m_bus.send(signal);
}

void MockTransactions::addForeign(const QString &name, const QString &method, const QVariantMap &properties,
                                  bool holds)
{
    const QString path = u"/%1_%2"_s.arg(m_next++).arg(name);
    m_transactions[path] = properties;
    if (holds) {
        m_holding = path;
        m_holdingMethod = method;
    }
}

bool MockTransactions::handleMessage(const QDBusMessage &message, const QDBusConnection &)
{
    const QString path = message.path();
    const QString member = message.member();
    if (path == managerPath && member == u"CreateTransaction"_s) {
        const QString made = u"/%1_abcdef"_s.arg(m_next++);
        m_transactions[made] = {{u"Role"_s, 0u},          {u"Status"_s, 2u},
                                {u"Percentage"_s, 101u},  {u"AllowCancel"_s, false},
                                {u"LastPackage"_s, QString()}, {u"DownloadSizeRemaining"_s, 0ull},
                                {u"TransactionFlags"_s, 0ull}};
        m_bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(made))));
        return true;
    }
    if (path == managerPath && member == u"GetTransactionList"_s) {
        QList<QDBusObjectPath> paths;
        for (auto it = m_transactions.cbegin(); it != m_transactions.cend(); ++it)
            paths << QDBusObjectPath(it.key());
        m_bus.send(message.createReply(QVariant::fromValue(paths)));
        return true;
    }
    if (!m_transactions.contains(path))
        return false;
    if (message.interface() == propertiesInterface && member == u"GetAll"_s) {
        m_bus.send(message.createReply(m_transactions.value(path)));
        return true;
    }
    if (member == u"SetHints"_s) {
        m_hinted = true;
        m_bus.send(message.createErrorReply(QDBusError::AccessDenied, u"Rejected send message"_s));
        return true;
    }
    if (member == u"Cancel"_s) {
        m_calls << u"Cancel"_s;
        // It says so first. One that tries to get the lock goes on for up to
        // ten seconds: here until finish().
        const bool tries = m_transactions.value(path).value(u"Status"_s).toUInt() == waitingForLock;
        setProperties(path, {{u"Status"_s, 19u}, {u"AllowCancel"_s, false}});
        m_bus.send(message.createReply());
        if (path == m_holding && !tries)
            finish(17, u"The task was stopped"_s);
        return true;
    }
    QString call = member;
    const QString method = called(message, m_transactions[path], call);
    if (method.isEmpty())
        return false;
    m_calls << call;
    m_bus.send(message.createReply());
    // Waiting for a password, whether or not anybody is asked for one; waiting
    // its turn; set-up; and loading apt's cache, before it has the lock.
    for (const uint status : {31u, 1u, 2u, loadingCache})
        setProperties(path, {{u"Status"_s, status}});
    // As PackageKit: the call returns, and the work goes on.
    if (m_held.removeOne(method)) {
        m_holding = path;
        m_holdingMethod = method;
    } else {
        QTimer::singleShot(0, this, [this, path, method] { run(path, method); });
    }
    return true;
}

void MockTransactions::run(const QString &path, const QString &method)
{
    const auto failure = m_failures.value(method);
    // It tries once a second, and loads the cache anew each time.
    if (failure.first == 26) {
        for (const uint status : {waitingForLock, loadingCache, waitingForLock, loadingCache})
            setProperties(path, {{u"Status"_s, status}});
    } else if (failure.first == 0) {
        // It has what it needs, and begins.
        setProperties(path, {{u"Status"_s, 4u}});
    }
    end(path, method, failure.first, failure.second);
}

void MockTransactions::end(QString path, const QString &method, uint code, const QString &details)
{
    if (!m_transactions.contains(path))
        return;
    if (code != 0) {
        emitSignal(path, u"ErrorCode"_s, {code, details});
        finished(path, code == 17 ? 3 : 2);
        return;
    }
    work(path, method);
    finished(path, 1);
}

void MockTransactions::finished(QString path, uint exit)
{
    if (path == m_holding)
        m_holding.clear();
    m_transactions.remove(path);
    emitSignal(path, u"Finished"_s, {exit, 1234u});
}

void MockTransactions::step(uint status, uint percentage, bool allowCancel, const QString &package)
{
    if (m_holding.isEmpty())
        return;
    setProperties(m_holding,
                  {{u"Status"_s, status}, {u"Percentage"_s, percentage}, {u"AllowCancel"_s, allowCancel}});
    if (!package.isEmpty())
        emitPackage(m_holding, {status == 8 ? 10u : 12u, id(package, u"1"_s), {}});
}

void MockTransactions::requireRestart()
{
    if (!m_holding.isEmpty())
        emitSignal(m_holding, u"RequireRestart"_s, {4u, u"apt-backend;;;"_s});
}

void MockTransactions::finish(uint code, const QString &details)
{
    if (!m_holding.isEmpty())
        end(m_holding, m_holdingMethod, code, details);
}
