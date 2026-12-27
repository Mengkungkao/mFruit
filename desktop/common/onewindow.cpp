#include "onewindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

namespace {
const QString shellName = u"org.mfruitos.Shell"_s;
const QString shellPath = u"/org/mfruitos/Shell"_s;
// Long enough for one that is still starting, from a slow card.
constexpr int answerWithin = 5000;
} // namespace

OneWindow::OneWindow(const QString &app, const QLoggingCategory &log, QObject *parent)
    : QObject(parent)
    , m_app(app)
    , m_path(u'/' + QString(app).replace(u'.', u'/'))
    , m_log(log)
{
}

OneWindow::Claim OneWindow::claim(const QString &page)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(m_log, "no session bus: a second one will open a window of its own");
        return First;
    }
    // On the bus before the name is, so that nobody finds the name without it.
    bus.registerObject(m_path, m_app, this, QDBusConnection::ExportScriptableSlots);
    // More than once: the one that has the name may be about to end.
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto taken = bus.interface()->registerService(m_app, QDBusConnectionInterface::DontQueueService,
                                                            QDBusConnectionInterface::DontAllowReplacement);
        if (!taken.isValid()) {
            qCWarning(m_log, "cannot take the name %s on the session bus: %s", qPrintable(m_app),
                      qPrintable(taken.error().message()));
            return First;
        }
        if (taken.value() == QDBusConnectionInterface::ServiceRegistered)
            return First;
        QDBusMessage open = QDBusMessage::createMethodCall(m_app, m_path, m_app, u"Open"_s);
        open << page;
        const QDBusMessage answer = bus.call(open, QDBus::Block, answerWithin);
        if (answer.type() == QDBusMessage::ReplyMessage) {
            bus.unregisterObject(m_path);
            return PassedOn;
        }
        if (bus.interface()->isServiceRegistered(m_app))
            break;
    }
    bus.unregisterObject(m_path);
    return NoAnswer;
}

void OneWindow::Open(const QString &page)
{
    qCDebug(m_log, "window: opened again, at \"%s\"", qPrintable(page));
    if (!page.isEmpty())
        Q_EMIT pageRequested(page);
    // Closed, but still at work.
    if (m_window && !m_window->isVisible())
        m_window->show();
    comeForward();
}

void OneWindow::comeForward()
{
    QDBusMessage show = QDBusMessage::createMethodCall(shellName, shellPath, shellName, u"ShowApp"_s);
    show.setAutoStartService(false);
    show << QString(m_app + u".desktop"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(show), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<bool> reply = *watcher;
        if (reply.isValid() && reply.value())
            return;
        // Another desktop's shell, or none: its compositor may agree.
        qCDebug(m_log, "window: the shell did not bring it forward: %s", qPrintable(reply.error().message()));
        if (m_window)
            m_window->requestActivate();
    });
}
