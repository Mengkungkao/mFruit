#include "mockpackagekit.h"
#include "softwareupdates.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.freedesktop.PackageKit"_s;
const QString managerPath = u"/org/freedesktop/PackageKit"_s;
const QString transactionInterface = u"org.freedesktop.PackageKit.Transaction"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

const QTemporaryDir &folder()
{
    static const QTemporaryDir dir;
    return dir;
}

QString rebootRequired()
{
    return folder().filePath(u"reboot-required"_s);
}

QString countFile()
{
    return folder().filePath(u"updates"_s);
}

QString note()
{
    return folder().filePath(u"note"_s);
}

void put(const QString &path, const QByteArray &text)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
        qFatal("cannot write %s", qPrintable(path));
}
} // namespace

MockPackageKit::MockPackageKit(QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"), u"mockpackagekit"_s))
{
}

void MockPackageKit::isolate()
{
    SoftwareUpdates::setFiles(rebootRequired(), countFile(), note());
}

void MockPackageKit::setFiles(bool needed, int count)
{
    QFile::remove(rebootRequired());
    QFile::remove(countFile());
    QFile::remove(note());
    if (needed)
        put(rebootRequired(), "");
    if (count >= 0)
        put(countFile(), QByteArray::number(count) + '\n');
}

QString MockPackageKit::introspect(const QString &) const
{
    return {};
}

bool MockPackageKit::start()
{
    return m_bus.registerVirtualObject(u"/"_s, this, QDBusConnection::SubPath) && m_bus.registerService(service);
}

void MockPackageKit::stop()
{
    m_bus.unregisterService(service);
    m_bus.unregisterObject(u"/"_s, QDBusConnection::UnregisterTree);
    m_transactions.clear();
    m_holding.clear();
}

void MockPackageKit::reset()
{
    m_updates.clear();
    m_consequences.clear();
    m_downloadSize = 0;
    m_failures.clear();
    m_held.clear();
    m_holding.clear();
    m_transactions.clear();
    m_calls.clear();
    m_hints.clear();
    m_flags = 0;
    setFiles(false, -1);
}

QString MockPackageKit::id(const QString &name, const QString &version)
{
    return name + u';' + version + u";arm64;test"_s;
}

void MockPackageKit::addUpdate(const QString &name, const QString &version, const QString &summary, uint info)
{
    m_updates << Package{info, id(name, version), summary};
}

void MockPackageKit::addConsequence(const QString &what, const QString &name, const QString &version)
{
    m_consequences << Package{what == u"remove"_s ? 13u : 12u, id(name, version), u"Another package"_s};
}

void MockPackageKit::fail(const QString &method, uint code, const QString &details)
{
    if (code == 0)
        m_failures.remove(method);
    else
        m_failures[method] = {code, details};
}

void MockPackageKit::emitSignal(const QString &path, const QString &name, const QVariantList &arguments)
{
    QDBusMessage signal = QDBusMessage::createSignal(path, transactionInterface, name);
    signal.setArguments(arguments);
    m_bus.send(signal);
}

void MockPackageKit::emitPackage(const QString &path, const Package &package)
{
    emitSignal(path, u"Package"_s, {package.info, package.id, package.summary});
}

void MockPackageKit::setProperties(const QString &path, const QVariantMap &properties)
{
    m_transactions[path].insert(properties);
    QDBusMessage signal = QDBusMessage::createSignal(path, propertiesInterface, u"PropertiesChanged"_s);
    signal.setArguments({transactionInterface, properties, QStringList()});
    m_bus.send(signal);
}

bool MockPackageKit::handleMessage(const QDBusMessage &message, const QDBusConnection &)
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
        m_hints = message.arguments().value(0).toStringList();
        m_bus.send(message.createReply());
        return true;
    }
    if (member == u"Cancel"_s) {
        m_calls << u"Cancel"_s;
        m_bus.send(message.createReply());
        if (path == m_holding)
            finish(17, u"The task was stopped"_s);
        return true;
    }
    QString method = member;
    if (member == u"UpdatePackages"_s) {
        const qulonglong flags = message.arguments().value(0).toULongLong();
        const bool simulated = (flags & 4) != 0;
        method = simulated ? u"simulate"_s : member;
        if (!simulated)
            m_flags = flags;
        QStringList names;
        const QStringList ids = message.arguments().value(1).toStringList();
        for (const QString &package : ids)
            names << package.section(u';', 0, 0);
        m_calls << method + u' ' + names.join(u' ');
        m_transactions[path].insert(u"Role"_s, 22u);
        m_transactions[path].insert(u"TransactionFlags"_s, flags);
    } else if (member == u"RefreshCache"_s || member == u"GetUpdates"_s) {
        m_calls << method;
        m_transactions[path].insert(u"Role"_s, member == u"GetUpdates"_s ? 9u : 13u);
    } else {
        return false;
    }
    m_bus.send(message.createReply());
    // As PackageKit: the call returns, and the work goes on.
    if (m_held.removeOne(method)) {
        m_holding = path;
        m_holdingMethod = method;
    } else {
        QTimer::singleShot(0, this, [this, path, method] { run(path, method); });
    }
    return true;
}

void MockPackageKit::run(const QString &path, const QString &method)
{
    const auto failure = m_failures.value(method);
    end(path, method, failure.first, failure.second);
}

void MockPackageKit::end(QString path, const QString &method, uint code, const QString &details)
{
    if (!m_transactions.contains(path))
        return;
    if (code != 0) {
        emitSignal(path, u"ErrorCode"_s, {code, details});
        finished(path, code == 17 ? 3 : 2);
        return;
    }
    if (method == u"GetUpdates"_s) {
        // As the real one: how urgent an update is comes twice, the second
        // time in the upper half of the number.
        for (const Package &package : std::as_const(m_updates)) {
            const uint urgency = package.info == 9 ? 0 : package.info;
            emitPackage(path, {package.info | (urgency << 16), package.id, package.summary});
        }
    } else if (method == u"simulate"_s) {
        for (const Package &package : std::as_const(m_updates)) {
            if (package.info != 9)
                emitPackage(path, {11, package.id, package.summary});
        }
        for (const Package &package : std::as_const(m_consequences))
            emitPackage(path, package);
        setProperties(path, {{u"DownloadSizeRemaining"_s, m_downloadSize}});
    } else if (method == u"UpdatePackages"_s) {
        for (const Package &package : std::as_const(m_updates)) {
            if (package.info != 9)
                emitPackage(path, {18, package.id, package.summary});
        }
        m_updates.removeIf([](const Package &package) { return package.info != 9; });
        m_consequences.clear();
        m_downloadSize = 0;
    }
    finished(path, 1);
}

void MockPackageKit::finished(QString path, uint exit)
{
    if (path == m_holding)
        m_holding.clear();
    m_transactions.remove(path);
    emitSignal(path, u"Finished"_s, {exit, 1234u});
}

void MockPackageKit::step(uint status, uint percentage, bool allowCancel, const QString &package)
{
    if (m_holding.isEmpty())
        return;
    setProperties(m_holding,
                  {{u"Status"_s, status}, {u"Percentage"_s, percentage}, {u"AllowCancel"_s, allowCancel}});
    if (!package.isEmpty())
        emitPackage(m_holding, {status == 8 ? 10u : 12u, id(package, u"1"_s), {}});
}

void MockPackageKit::requireRestart()
{
    if (!m_holding.isEmpty())
        emitSignal(m_holding, u"RequireRestart"_s, {4u, u"apt-backend;;;"_s});
}

void MockPackageKit::finish(uint code, const QString &details)
{
    if (!m_holding.isEmpty())
        end(m_holding, m_holdingMethod, code, details);
}

void MockPackageKit::startForeign()
{
    // One that only asks, and one that installs.
    m_transactions[u"/%1_question"_s.arg(m_next++)] = {{u"Role"_s, 9u}, {u"TransactionFlags"_s, 0ull}};
    m_holding = u"/%1_foreign"_s.arg(m_next++);
    m_holdingMethod = u"UpdatePackages"_s;
    m_transactions[m_holding] = {{u"Role"_s, 22u},       {u"Status"_s, 9u},       {u"Percentage"_s, 40u},
                                 {u"AllowCancel"_s, false}, {u"TransactionFlags"_s, 2ull},
                                 {u"LastPackage"_s, QString()}, {u"DownloadSizeRemaining"_s, 0ull}};
}
