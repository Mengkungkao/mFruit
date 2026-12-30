#include "passwordwindow.h"

#include "desktoplook.h"

#include <QGuiApplication>
#include <QVariantMap>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// Whose password sudo takes: the one's who runs this.
QVariantMap person()
{
    const passwd *entry = getpwuid(getuid());
    const QString name = entry != nullptr ? QString::fromLocal8Bit(entry->pw_name) : u"You"_s;
    QString realName = entry != nullptr ? QString::fromLocal8Bit(entry->pw_gecos).section(u',', 0, 0).trimmed()
                                        : QString();
    if (realName.isEmpty())
        realName = name;
    QString initials;
    const QStringList words = realName.split(u' ', Qt::SkipEmptyParts);
    for (const QString &word : {words.value(0), words.size() > 1 ? words.last() : QString()})
        initials += word.left(1).toUpper();
    return {{u"name"_s, name}, {u"realName"_s, realName}, {u"initials"_s, initials}};
}
} // namespace

PasswordWindow::PasswordWindow(const QString &app, bool installing, bool again, QObject *parent)
    : QObject(parent)
{
    const DesktopLook look;
    m_engine.setInitialProperties({{u"request"_s,
                                    QVariantMap{{u"app"_s, app},
                                                {u"installing"_s, installing},
                                                {u"wrong"_s, again},
                                                {u"person"_s, person()},
                                                {u"dark"_s, look.dark()},
                                                {u"accent"_s, look.accent()}}}});
    if (QGuiApplication::platformName().startsWith("wayland"_L1))
        m_engine.loadFromModule("MFruit.StorePassword", "PasswordOverlay");
    if (m_engine.rootObjects().isEmpty())
        m_engine.loadFromModule("MFruit.StorePassword", "PasswordPlain");
    if (m_engine.rootObjects().isEmpty())
        return;
    m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().first());
    const QObject *view = m_window != nullptr ? m_window->findChild<QObject *>(u"view"_s) : nullptr;
    if (view == nullptr) {
        m_window = nullptr;
        return;
    }
    connect(view, SIGNAL(answered(QString)), this, SIGNAL(answered(QString)));
    connect(view, SIGNAL(cancelled()), this, SIGNAL(cancelled()));
    // Only now: a layer-shell surface has to know its layer before it shows.
    m_window->show();
}
