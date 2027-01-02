// Locks the desktop: at once with Control Centre's button, and by itself once
// the screen has been off for as long as the person chose on Settings' Lock
// Screen page (LockChoices). The lock screen is a program of its own,
// mfruit-lock, which systemd starts and keeps (mfruitos-lock.service), so that
// the desktop stays locked whatever becomes of the shell. Super+L starts it
// without the shell (desktop/session/labwc/rc.xml).
//
//     Binding { target: Locker; property: "screenOff"; value: Rest.resting }
#pragma once

#include "lockchoices.h"

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QQmlEngine;
class QJSEngine;

class Locker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The lock screen is installed.
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool screenOff READ screenOff WRITE setScreenOff NOTIFY screenOffChanged)

public:
    using Start = std::function<void()>;
    // Calls back with whether the lock screen runs.
    using Ask = std::function<void(std::function<void(bool)>)>;

    static Locker *create(QQmlEngine *, QJSEngine *);
    Locker(bool available, Start start, Ask ask, QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool screenOff() const { return m_screenOff; }
    void setScreenOff(bool off);

    // Now, as the person asked.
    Q_INVOKABLE void now();
    // Whether it is locked now: looked() says.
    Q_INVOKABLE void look();

Q_SIGNALS:
    void screenOffChanged();
    void looked(bool locked);

private:
    void follow();

    bool m_available;
    Start m_start;
    Ask m_ask;
    LockChoices m_choices;
    QTimer m_wait;
    bool m_screenOff = false;
};
