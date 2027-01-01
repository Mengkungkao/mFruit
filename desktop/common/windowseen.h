// Whether anybody can see a window now, for what looks again and again while
// it is open:
//
//     WindowSeen { id: eyes; window: window }
//     ... Timer { running: eyes.seen }
//
// The compositor asks a window for no more pictures while its screen is off,
// it is minimised, or others cover it. Qt notices when the window next has
// something to draw, and says so (QWindow::isExposed). It counts after two
// seconds: a computer that is busy asks late too.
#pragma once

#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class WindowSeen : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    // Also before the window first shows, and without one.
    Q_PROPERTY(bool seen READ seen NOTIFY seenChanged)

public:
    explicit WindowSeen(QObject *parent = nullptr);

    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    bool seen() const { return m_seen; }

    static constexpr int patience = 2000;

    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    void windowChanged();
    void seenChanged();

private:
    void set(bool seen);

    QPointer<QQuickWindow> m_window;
    QTimer m_patience;
    bool m_seen = true;
};
