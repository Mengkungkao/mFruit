// Where a shell window takes the pointer: the rest of it lets taps and the
// pointer through to whatever is under it. The dock's surface is as wide as
// the screen and taller than its shelf, so that its icons can grow and its
// names show above the shelf without the surface changing size; only the
// shelf, and the grown icons while the pointer is on them, take input.
//
//     InputRegion { window: dock; rect: shelf.inputRect }
//
// On Wayland this is the surface's input region (QWindow::setMask). An
// empty rect takes the whole window.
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

public:
    explicit InputRegion(QObject *parent = nullptr);

    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    QRectF rect() const { return m_rect; }
    void setRect(const QRectF &rect);

    // The region for a rect: rounded out to whole pixels; none for an empty
    // rect.
    static QRegion regionFor(const QRectF &rect);

Q_SIGNALS:
    void windowChanged();
    void rectChanged();

private:
    void apply();

    QPointer<QQuickWindow> m_window;
    QRectF m_rect;
};
