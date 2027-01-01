#include "paneltouch.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QTouchEvent>
#include <utility>

void PanelTouch::setTarget(QQuickWindow *window)
{
    if (window == m_window)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    if (m_window)
        m_window->installEventFilter(this);
    Q_EMIT targetChanged();
}

QPointF PanelTouch::turned(QPointF part, int turns)
{
    switch (turns) {
    case 1:
        return {1 - part.y(), part.x()};
    case 2:
        return {1 - part.x(), 1 - part.y()};
    case 3:
        return {part.y(), 1 - part.x()};
    default:
        return part;
    }
}

QPointF PanelTouch::placed(const QPointF &position) const
{
    const QPointF on = turned({position.x() / m_window->width(), position.y() / m_window->height()}, m_turns);
    return {m_place.x() + on.x() * m_place.width(), m_place.y() + on.y() * m_place.height()};
}

void PanelTouch::send(QEvent::Type type, const QPointF &at, ulong timestamp)
{
    if (!m_window)
        return;
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, at, at, m_window->mapToGlobal(at), button, buttons, Qt::NoModifier);
    event.setTimestamp(timestamp);
    QCoreApplication::sendEvent(m_window, &event);
}

bool PanelTouch::eventFilter(QObject *object, QEvent *event)
{
    const bool touch = event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate
        || event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel;
    if (!touch || object != m_window || m_place.isEmpty() || m_window->width() <= 0 || m_window->height() <= 0)
        return QObject::eventFilter(object, event);

    auto *given = static_cast<QTouchEvent *>(event);
    const auto time = ulong(given->timestamp());
    // Nothing is to become a click at the place it came from.
    given->accept();
    if (event->type() == QEvent::TouchCancel) {
        // Let go of where there is nothing.
        if (std::exchange(m_finger, -1) >= 0)
            send(QEvent::MouseButtonRelease, {-1, -1}, time);
        return true;
    }
    for (const QEventPoint &point : given->points()) {
        const QPointF at = placed(point.position());
        if (point.state() == QEventPoint::Pressed) {
            if (m_finger >= 0)
                send(QEvent::MouseButtonRelease, m_at, time);
            m_finger = point.id();
            m_at = at;
            send(QEvent::MouseButtonPress, at, time);
        } else if (point.id() == m_finger && point.state() == QEventPoint::Updated) {
            m_at = at;
            send(QEvent::MouseMove, at, time);
        } else if (point.id() == m_finger && point.state() == QEventPoint::Released) {
            m_finger = -1;
            send(QEvent::MouseButtonRelease, at, time);
        }
    }
    return true;
}
