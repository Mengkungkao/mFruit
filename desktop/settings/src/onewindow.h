// Only one Settings: the first has the name org.mfruitos.Settings on the
// session bus, with the interface of the same name at /org/mfruitos/Settings:
//
//     Open(s page)    comes forward, at "raspberry-pi" or "raspberry-pi/i2c";
//                     at the page it shows when page is empty
//
// A Settings started while there is one passes its page on and ends.
//
// A Wayland window cannot bring itself forward. The shell can (ShowApp of
// org.mfruitos.Shell), so Settings asks it to.
#pragma once

#include <QObject>
#include <QPointer>
#include <QWindow>

class OneWindow : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Settings")

public:
    enum Claim {
        First,      // this is the one: open the window
        PassedOn,   // there is one already, and it has the page
        NoAnswer,   // there is one already, and it hangs
    };

    explicit OneWindow(QObject *parent = nullptr);

    // Takes the name, or passes the page on to the one that has it. First
    // without a session bus: there is nobody to ask.
    Claim claim(const QString &page);
    void setWindow(QWindow *window) { m_window = window; }

public Q_SLOTS:
    Q_SCRIPTABLE void Open(const QString &page);

Q_SIGNALS:
    void pageRequested(const QString &page);

private:
    void comeForward();

    QPointer<QWindow> m_window;
};
