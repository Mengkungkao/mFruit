#include "onewindow.h"

#include "logging.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

namespace {
const QString settingsName = u"org.mfruitos.Settings"_s;
const QString settingsPath = u"/org/mfruitos/Settings"_s;
const QString shellName = u"org.mfruitos.Shell"_s;
const QString shellPath = u"/org/mfruitos/Shell"_s;
// Long enough for one that is still starting, from a slow card.
constexpr int answerWithin = 5000;
} // namespace

OneWindow::OneWindow(QObject *parent)
    : QObject(parent)
{
}

OneWindow::Claim OneWindow::claim(const QString &page)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(lcSettings, "no session bus: a second Settings will open a window of its own");
        return First;
    }
    // On the bus before the name is, so that nobody finds the name without it.
    bus.registerObject(settingsPath, this, QDBusConnection::ExportScriptableSlots);
    // More than once: the one that has the name may be about to end.
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto taken = bus.interface()->registerService(settingsName, QDBusConnectionInterface::DontQueueService,
                                                            QDBusConnectionInterface::DontAllowReplacement);
        if (!taken.isValid()) {
            qCWarning(lcSettings, "cannot take the name %s on the session bus: %s", qPrintable(settingsName),
                      qPrintable(taken.error().message()));
            return First;
        }
        if (taken.value() == QDBusConnectionInterface::ServiceRegistered)
            return First;
        QDBusMessage open = QDBusMessage::createMethodCall(settingsName, settingsPath, settingsName, u"Open"_s);
        open << page;
        const QDBusMessage answer = bus.call(open, QDBus::Block, answerWithin);
        if (answer.type() == QDBusMessage::ReplyMessage) {
            bus.unregisterObject(settingsPath);
            return PassedOn;
        }
        if (bus.interface()->isServiceRegistered(settingsName))
            break;
    }
    bus.unregisterObject(settingsPath);
    return NoAnswer;
}

void OneWindow::Open(const QString &page)
{
    qCDebug(lcSettings, "window: opened again, at \"%s\"", qPrintable(page));
    if (!page.isEmpty())
        Q_EMIT pageRequested(page);
    comeForward();
}

void OneWindow::comeForward()
{
    QDBusMessage show = QDBusMessage::createMethodCall(shellName, shellPath, shellName, u"ShowApp"_s);
    show.setAutoStartService(false);
    show << u"org.mfruitos.Settings.desktop"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(show), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<bool> reply = *watcher;
        if (reply.isValid() && reply.value())
            return;
        // Another desktop's shell, or none: its compositor may agree.
        qCDebug(lcSettings, "window: the shell did not bring it forward: %s", qPrintable(reply.error().message()));
        if (m_window)
            m_window->requestActivate();
    });
}
