// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include <gio/gio.h>

#include "accesschoices.h"
#include "apps.h"
#include "keyboard.h"
#include "keyboarddevices.h"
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
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"sm.puri.OSK0"_s;
const QString path = u"/sm/puri/OSK0"_s;
const QString interface = u"sm.puri.OSK0"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
// Whether squeekboard opens by itself for a text field.
const char *schemaId = "org.gnome.desktop.a11y.applications";
const char *opensByItself = "screen-keyboard-enabled";
constexpr int graceMs = 5000;
constexpr int startMs = 15000;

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

GSettings *newSettings()
{
    // GSettings aborts on a schema it does not have: look first.
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, schemaId, TRUE) : nullptr;
    const bool usable = schema && g_settings_schema_has_key(schema, opensByItself);
    if (schema)
        g_settings_schema_unref(schema);
    if (usable)
        return g_settings_new(schemaId);
    qCWarning(lcControl) << "no GSettings schema" << schemaId
                         << "(gsettings-desktop-schemas): the on-screen keyboard does not follow the keyboards";
    return nullptr;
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
    , m_devices(new KeyboardDevices(this))
    , m_access(new AccessChoices(this))
    , m_grace(new QTimer(this))
    , m_starting(new QTimer(this))
    , m_settings(newSettings())
{
    connect(m_devices, &KeyboardDevices::connectedChanged, this, &Keyboard::keyboardsChanged);
    connect(m_devices, &KeyboardDevices::connectedChanged, this, &Keyboard::devicesChanged);
    connect(m_devices, &KeyboardDevices::touchScreenChanged, this, &Keyboard::devicesChanged);
    connect(m_access, &AccessChoices::changed, this, [this] {
        applyRule();
        getReady();
    });
    bool given = false;
    const int grace = qEnvironmentVariableIntValue("MFRUIT_SHELL_OSK_GRACE", &given);
    m_grace->setSingleShot(true);
    connect(m_grace, &QTimer::timeout, this, &Keyboard::getReady);
    m_grace->start(given ? grace : graceMs);
    m_starting->setSingleShot(true);
    m_starting->setInterval(startMs);
    connect(m_starting, &QTimer::timeout, this, [this] {
        qCWarning(lcControl) << "the keyboard did not come up";
        giveUp();
    });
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

Keyboard::~Keyboard()
{
    if (m_settings)
        g_object_unref(m_settings);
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
    applyRule();
    getReady();
    Q_EMIT changed();
}

void Keyboard::applyRule()
{
    // Turned off with raspi-config: the setting is not the shell's to change.
    if (!m_settings || !m_available)
        return;
    auto *settings = static_cast<GSettings *>(m_settings);
    const bool on = m_asked || wanted();
    if (bool(g_settings_get_boolean(settings, opensByItself)) == on)
        return;
    g_settings_set_boolean(settings, opensByItself, on);
    qCDebug(lcControl) << "keyboard:" << (on ? "opens by itself" : "opens with the button only");
}

void Keyboard::setAsked(bool asked)
{
    m_asked = asked;
    applyRule();
}

bool Keyboard::passcodeButtons() const
{
    return m_devices->touchScreen() || !m_devices->connected();
}

void Keyboard::keyboardsChanged()
{
    applyRule();
    if (wanted())
        getReady();
    else if (m_visible && m_asked)
        setVisible(false);
    // One that opened by itself goes with the setting. Told to hide as well,
    // it would not come back for the same text field once unplugged.
}

bool Keyboard::wanted() const
{
    return !m_devices->connected() || m_access->keyboardAlways();
}

void Keyboard::getReady()
{
    if (m_available && !m_running && wanted() && !m_grace->isActive() && !m_starting->isActive())
        start(false);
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
    m_starting->stop();
    if (!running) {
        m_visible = false;
        setAsked(false);
    }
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
    if (!visible)
        setAsked(false);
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
    if (!QDBusConnection::sessionBus().isConnected()) {
        // No answer would ever come: refused, after this call returns, as a
        // reply would be.
        QMetaObject::invokeMethod(this, [this] { refused(u"no session bus"_s); }, Qt::QueuedConnection);
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"SetVisible"_s);
    message << visible;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            refused(reply.error().message());
    });
}

void Keyboard::refused(const QString &why)
{
    qCWarning(lcControl).noquote() << "the keyboard refused -" << why;
    if (!m_visible)
        giveUp();
}

void Keyboard::giveUp()
{
    const bool asked = m_asked;
    m_showWhenRunning = false;
    setAsked(false);
    if (asked)
        Q_EMIT failed();
}

void Keyboard::toggle()
{
    recheck();
    if (m_running) {
        const bool show = !m_visible;
        if (show)
            setAsked(true);
        setVisible(show);
        return;
    }
    if (m_starting->isActive()) {
        // On its way, to be ready or from an earlier press.
        m_showWhenRunning = true;
        setAsked(true);
        return;
    }
    if (m_available)
        start(true);
}

void Keyboard::start(bool show)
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
    if (!process.startDetached()) {
        qCWarning(lcControl).noquote() << "cannot start the keyboard -" << process.errorString();
        if (show)
            Q_EMIT failed();
        return;
    }
    qCDebug(lcControl).noquote() << "keyboard: starting" << command.join(u' ');
    m_starting->start();
    m_showWhenRunning = show;
    setAsked(show);
}
