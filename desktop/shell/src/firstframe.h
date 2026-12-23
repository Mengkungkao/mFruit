// Tells when a window has shown its first frame: drawn() comes on the GUI
// thread once Qt has handed the window's first frame to the compositor, at
// the size the compositor gave it. Qt's own frameSwapped comes on the render
// thread, where QML must not run, and for every frame.
//
//     FirstFrame { window: background; onDrawn: Splash.end() }
//
// grabToImage is no sign of it: Qt grabs an item of a window that has not
// been shown yet, at whatever size it has then.
#pragma once

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

class FirstFrame : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool done READ done NOTIFY drawn)

public:
    explicit FirstFrame(QObject *parent = nullptr);

    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    bool done() const { return m_done; }

Q_SIGNALS:
    void windowChanged();
    void drawn();

private:
    QPointer<QQuickWindow> m_window;
    QMetaObject::Connection m_connection;
    bool m_done = false;
};
