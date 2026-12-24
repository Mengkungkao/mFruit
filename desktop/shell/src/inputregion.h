// Where a shell window takes the pointer: the rest of it lets taps and the
// pointer through to whatever is under it. The dock's surface is as wide as
// the screen and taller than its shelf, so that its icons can grow and its
// names show above the shelf without the surface changing size; only the
// shelf, and the grown icons while the pointer is on them, take input.
//
//     InputRegion { window: dock; rect: shelf.inputRect }
//
// On Wayland this is the surface's input region (QWindow::setMask). An
// empty rect takes the whole window; with active false the window takes no
// input at all (Qt::WindowTransparentForInput). The compositor takes a new
// region with the window's next frame, so the window draws one at once: the
// change counts even when nothing on it moves.
#pragma once

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

class InputRegion : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(QRectF rect READ rect WRITE setRect NOTIFY rectChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    explicit InputRegion(QObject *parent = nullptr);

    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    QRectF rect() const { return m_rect; }
    void setRect(const QRectF &rect);
    bool active() const { return m_active; }
    void setActive(bool active);

    // The region for a rect: rounded out to whole pixels; none for an empty
    // rect.
    static QRegion regionFor(const QRectF &rect);

Q_SIGNALS:
    void windowChanged();
    void rectChanged();
    void activeChanged();

private:
    void apply();

    QPointer<QQuickWindow> m_window;
    QRectF m_rect;
    bool m_active = true;
};
