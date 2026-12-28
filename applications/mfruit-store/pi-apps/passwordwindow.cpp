#include "passwordwindow.h"

#include "desktoplook.h"

using namespace Qt::StringLiterals;

PasswordWindow::PasswordWindow(const QString &app, bool installing, bool again, QObject *parent)
    : QObject(parent)
{
    const DesktopLook look;
    m_engine.setInitialProperties({{u"app"_s, app},
                                   {u"installing"_s, installing},
                                   {u"wrong"_s, again},
                                   {u"dark"_s, look.dark()},
                                   {u"accent"_s, look.accent()}});
    m_engine.loadFromModule("MFruit.StorePassword", "PasswordView");
    if (m_engine.rootObjects().isEmpty())
        return;
    m_window = qobject_cast<QQuickWindow *>(m_engine.rootObjects().first());
    if (m_window == nullptr)
        return;
    connect(m_window, SIGNAL(answered(QString)), this, SIGNAL(answered(QString)));
    connect(m_window, SIGNAL(cancelled()), this, SIGNAL(cancelled()));
}
