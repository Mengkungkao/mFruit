#include "shellservice.h"
#include "homelayout.h"
#include "logging.h"
#include "pinned.h"
#include "windows.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QGuiApplication>
#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace {
const QString serviceName = u"org.mfruitos.Shell"_s;
const QString objectPath = u"/org/mfruitos/Shell"_s;
} // namespace

ShellService::ShellService(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(lcSearch) << "no session bus: the compositor's keys will not reach the shell -"
                            << bus.lastError().message();
        return;
    }
    if (!bus.registerObject(objectPath, this, QDBusConnection::ExportScriptableSlots)) {
        qCWarning(lcSearch) << "cannot put the shell on the session bus at" << objectPath;
        return;
    }
    const auto reply = bus.interface()->registerService(serviceName,
                                                        QDBusConnectionInterface::ReplaceExistingService,
                                                        QDBusConnectionInterface::AllowReplacement);
    if (!reply.isValid() || reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        qCWarning(lcSearch) << "cannot take the name" << serviceName << "on the session bus -"
                            << reply.error().message();
        return;
    }
    m_registered = true;
    qCDebug(lcSearch) << "search: on the session bus as" << serviceName;
}

ShellService *ShellService::create(QQmlEngine *, QJSEngine *)
{
    static ShellService *service = new ShellService(QCoreApplication::instance());
    QJSEngine::setObjectOwnership(service, QJSEngine::CppOwnership);
    return service;
}

void ShellService::ToggleSearch()
{
    qCDebug(lcSearch) << "search: toggle asked for on the session bus";
    Q_EMIT toggleSearchRequested();
}

bool ShellService::altHeld() const
{
    return QGuiApplication::queryKeyboardModifiers().testFlag(Qt::AltModifier);
}

void ShellService::NextWindow()
{
    qCDebug(lcSwitcher) << "switcher: next window asked for on the session bus";
    Q_EMIT switchRequested(1);
}

void ShellService::PreviousWindow()
{
    qCDebug(lcSwitcher) << "switcher: previous window asked for on the session bus";
    Q_EMIT switchRequested(-1);
}

void ShellService::ToggleSwitcher()
{
    qCDebug(lcSwitcher) << "switcher: toggle asked for on the session bus";
    Q_EMIT toggleSwitcherRequested();
}

void ShellService::ToggleControlCentre()
{
    qCDebug(lcControl) << "control centre: toggle asked for on the session bus";
    Q_EMIT toggleControlCentreRequested();
}

void ShellService::ToggleScreens()
{
    qCDebug(lcDisplays) << "displays: toggle asked for on the session bus";
    Q_EMIT toggleScreensRequested();
}

void ShellService::ToggleNotifications()
{
    qCDebug(lcNotifications) << "notifications: toggle asked for on the session bus";
    Q_EMIT toggleNotificationsRequested();
}

void ShellService::ResetDock()
{
    qCDebug(lcDock) << "dock: asked on the session bus to be as it was at first";
    Pinned::instance()->reset();
}

void ShellService::ResetHome()
{
    qCDebug(lcHome) << "home: asked on the session bus to be as it was at first";
    HomeLayout::instance()->reset();
}

bool ShellService::ShowApp(const QString &desktopId)
{
    const bool shown = Windows::instance()->activateApp(desktopId);
    qCDebug(lcWindows).noquote() << "windows:" << desktopId << "asked to come forward:"
                                 << (shown ? "it does" : "it has no window");
    return shown;
}
