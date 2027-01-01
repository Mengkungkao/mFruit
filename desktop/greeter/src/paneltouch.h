// Touch on a built-in panel, at the login screen. cage does not know which
// screen a touchscreen belongs to: it spreads the panel over all screens, and
// does not turn it along. The touches of the window go through here first and
// come out where the finger is, as wlroots does for a compositor that says
// which screen it is. They come out as the mouse: Qt has no public way to move
// a touch that keeps when it began, which a tap is measured by. A second
// finger takes over from the first, as when typing fast.
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QRectF>
#include <QtQml/qqmlregistration.h>

class PanelTouch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The window whose touches these are.
    Q_PROPERTY(QQuickWindow *target READ target WRITE setTarget NOTIFY targetChanged)
    // The panel's place in the window; touches stay as they are while it is
    // empty.
    Q_PROPERTY(QRectF place MEMBER m_place NOTIFY placeChanged)
    // How it is turned: wl_output.transform, 0 to 3 quarter turns.
    Q_PROPERTY(int turns MEMBER m_turns NOTIFY turnsChanged)

public:
    using QObject::QObject;

    QQuickWindow *target() const { return m_window; }
    void setTarget(QQuickWindow *window);

    // Where a touch at this part of the panel, 0 to 1 each way, is on a
    // screen turned like this, again 0 to 1.
    static QPointF turned(QPointF part, int turns);

    bool eventFilter(QObject *object, QEvent *event) override;

Q_SIGNALS:
    void targetChanged();
    void placeChanged();
    void turnsChanged();

private:
    QPointF placed(const QPointF &position) const;
    void send(QEvent::Type type, const QPointF &at, ulong timestamp);

    QPointer<QQuickWindow> m_window;
    QRectF m_place;
    int m_turns = 0;
    // The finger that is down, and where it is; -1 when none is.
    int m_finger = -1;
    QPointF m_at;
};
