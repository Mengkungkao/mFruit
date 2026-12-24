#include "inputregion.h"

InputRegion::InputRegion(QObject *parent)
    : QObject(parent)
{
}

QRegion InputRegion::regionFor(const QRectF &rect)
{
    return rect.isEmpty() ? QRegion() : QRegion(rect.toAlignedRect());
}

void InputRegion::setWindow(QQuickWindow *window)
{
    if (m_window == window)
        return;
    if (m_window)
        disconnect(m_window, nullptr, this, nullptr);
    m_window = window;
    if (m_window) {
        // Qt's Wayland window forgets a mask set before its surface exists,
        // and the surface comes and goes with the window: set it again when
        // the window shows and when the compositor gives it its size.
        connect(m_window, &QWindow::visibleChanged, this, &InputRegion::apply);
        connect(m_window, &QWindow::widthChanged, this, &InputRegion::apply);
        connect(m_window, &QWindow::heightChanged, this, &InputRegion::apply);
    }
    apply();
    Q_EMIT windowChanged();
}

void InputRegion::setRect(const QRectF &rect)
{
    if (m_rect == rect)
        return;
    m_rect = rect;
    apply();
    Q_EMIT rectChanged();
}

void InputRegion::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    apply();
    Q_EMIT activeChanged();
}

void InputRegion::apply()
{
    if (!m_window)
        return;
    m_window->setFlag(Qt::WindowTransparentForInput, !m_active);
    m_window->setMask(regionFor(m_rect));
    m_window->update();
}
