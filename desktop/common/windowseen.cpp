#include "windowseen.h"

#include <QEvent>

WindowSeen::WindowSeen(QObject *parent)
    : QObject(parent)
{
    m_patience.setSingleShot(true);
    m_patience.setInterval(patience);
    connect(&m_patience, &QTimer::timeout, this, [this] { set(false); });
}

void WindowSeen::setWindow(QQuickWindow *window)
{
    if (window == m_window)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    m_patience.stop();
    if (window)
        window->installEventFilter(this);
    set(true);
    Q_EMIT windowChanged();
}

bool WindowSeen::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window && event->type() == QEvent::Expose) {
        if (m_window->isExposed()) {
            m_patience.stop();
            set(true);
        } else if (m_seen && !m_patience.isActive()) {
            m_patience.start();
        }
    }
    return QObject::eventFilter(watched, event);
}

void WindowSeen::set(bool seen)
{
    if (seen == m_seen)
        return;
    m_seen = seen;
    Q_EMIT seenChanged();
}
