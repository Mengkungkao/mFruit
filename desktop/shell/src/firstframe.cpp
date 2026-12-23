#include "firstframe.h"

FirstFrame::FirstFrame(QObject *parent)
    : QObject(parent)
{
}

void FirstFrame::setWindow(QQuickWindow *window)
{
    if (m_window == window)
        return;
    disconnect(m_connection);
    m_window = window;
    if (m_window && !m_done) {
        // Queued: frameSwapped is emitted on the render thread.
        m_connection = connect(m_window, &QQuickWindow::frameSwapped, this, [this] {
            if (m_done)
                return;
            m_done = true;
            disconnect(m_connection);
            Q_EMIT drawn();
        }, Qt::QueuedConnection);
    }
    Q_EMIT windowChanged();
}
