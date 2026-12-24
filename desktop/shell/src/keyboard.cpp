#include "keyboard.h"
#include "apps.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QRandomGenerator>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"sm.puri.OSK0"_s;
const QString path = u"/sm/puri/OSK0"_s;
const QString interface = u"sm.puri.OSK0"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;

// The tests point these at made-up files.
QString setting(const char *name, const QString &otherwise)
{
    const QString value = qEnvironmentVariable(name);
    return value.isEmpty() ? otherwise : value;
}

bool executable(const QString &file)
{
    const QFileInfo info(file);
    return info.isFile() && info.isExecutable();
}
} // namespace

Keyboard::Keyboard(QObject *parent)
    : QObject(parent)
    , m_autostart(setting("MFRUIT_SHELL_OSK_AUTOSTART", u"/etc/xdg/autostart/squeekboard.desktop"_s))
    , m_sbout(setting("MFRUIT_SHELL_OSK_SBOUT", u"/usr/bin/sbout"_s))
    , m_squeekboard(setting("MFRUIT_SHELL_OSK_SQUEEKBOARD", u"/usr/bin/squeekboard"_s))
    , m_watcher(new QDBusServiceWatcher(service, QDBusConnection::sessionBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_files(new QFileSystemWatcher(this))
{
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Keyboard::ownerChanged);
    QDBusConnection::sessionBus().connect(service, path, properties, u"PropertiesChanged"_s, this,
                                          SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    // raspi-config writes and removes the autostart file: watch its folder,
    // which stays.
    const QString folder = QFileInfo(m_autostart).absolutePath();
    if (QFileInfo(folder).isDir())
        m_files->addPath(folder);
    connect(m_files, &QFileSystemWatcher::directoryChanged, this, &Keyboard::recheck);
    recheck();
    // Already running (the session started it): ask, without waiting.
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s,
                                                          u"org.freedesktop.DBus"_s, u"GetNameOwner"_s);
    message << service;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        if (!reply.isError())
            ownerChanged(service, QString(), reply.value());
    });
}

QStringList Keyboard::startCommand(const QString &sbout, const QString &squeekboard)
{
    if (executable(sbout))
        return {sbout};
    if (executable(squeekboard))
        return {squeekboard};
    return {};
}

void Keyboard::recheck()
{
    const bool available = QFileInfo::exists(m_autostart) && executable(m_squeekboard);
    if (available == m_available)
        return;
    m_available = available;
    qCDebug(lcControl) << "keyboard:" << (available ? "available" : "unavailable");
    Q_EMIT changed();
}

void Keyboard::ownerChanged(const QString &name, const QString &, const QString &newOwner)
{
    if (name != service)
        return;
    const bool running = !newOwner.isEmpty();
    if (running == m_running)
        return;
    m_running = running;
    qCDebug(lcControl) << "keyboard:" << (running ? "running" : "gone");
    if (!running)
        m_visible = false;
    Q_EMIT changed();
    if (!running)
        return;
    if (m_showWhenRunning) {
        m_showWhenRunning = false;
        setVisible(true);
    } else {
        readVisible();
    }
}

void Keyboard::readVisible()
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, properties, u"Get"_s);
    message << interface << u"Visible"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        if (!reply.isError())
            visibleRead(reply.value().variant().toBool());
    });
}

void Keyboard::visibleRead(bool visible)
{
    if (!m_running || visible == m_visible)
        return;
    m_visible = visible;
    qCDebug(lcControl) << "keyboard:" << (visible ? "shown" : "hidden");
    Q_EMIT changed();
}

void Keyboard::propertiesChanged(const QString &changedInterface, const QVariantMap &changed,
                                 const QStringList &invalidated)
{
    if (changedInterface != interface)
        return;
    if (changed.contains(u"Visible"_s))
        visibleRead(changed.value(u"Visible"_s).toBool());
    else if (invalidated.contains(u"Visible"_s))
        readVisible();
}

void Keyboard::setVisible(bool visible)
{
    qCDebug(lcControl) << "control centre: keyboard" << (visible ? "show" : "hide");
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"SetVisible"_s);
    message << visible;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcControl).noquote() << "the keyboard refused - " << reply.error().message();
    });
}

void Keyboard::toggle()
{
    recheck();
    if (m_running) {
        setVisible(!m_visible);
        return;
    }
    if (m_available)
        start();
}

void Keyboard::start()
{
    const QStringList argv = startCommand(m_sbout, m_squeekboard);
    if (argv.isEmpty())
        return;
    const QString random = QString::number(QRandomGenerator::global()->generate64(), 16);
    const QStringList command = Apps::scopeCommand(u"squeekboard.desktop"_s, random) + argv;
    QProcess process;
    process.setProgram(command.first());
    process.setArguments(command.mid(1));
    process.setStandardInputFile(QProcess::nullDevice());
    process.setProcessEnvironment(Apps::appEnvironment(QProcessEnvironment::systemEnvironment()));
    process.setWorkingDirectory(QDir::homePath());
    m_showWhenRunning = true;
    if (!process.startDetached()) {
        m_showWhenRunning = false;
        qCWarning(lcControl).noquote() << "cannot start the keyboard -" << process.errorString();
        return;
    }
    qCDebug(lcControl).noquote() << "keyboard: starting" << command.join(u' ');
}
