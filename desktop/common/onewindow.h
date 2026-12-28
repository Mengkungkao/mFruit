// Only one window of an app, for Settings and mFruit Store: the first has the
// app's name on the session bus, such as org.mfruitos.Settings, with the
// interface of the same name at /org/mfruitos/Settings:
//
//     Open(s page)    comes forward, at the page, such as "raspberry-pi/i2c"
//                     in Settings; at the page it shows when page is empty
//
// An app started while there is one passes its page on and ends.
//
// A Wayland window cannot bring itself forward. The shell can (ShowApp of
// org.mfruitos.Shell), so the app asks it to.
#pragma once

#include <QLoggingCategory>
#include <QObject>
#include <QPointer>
#include <QWindow>

class OneWindow : public QObject
{
    Q_OBJECT

public:
    enum Claim {
        First,      // this is the one: open the window
        PassedOn,   // there is one already, and it has the page
        NoAnswer,   // there is one already, and it hangs
    };

    // The app's name on the bus, which its desktop file has too, and where
    // it logs.
    OneWindow(const QString &app, const QLoggingCategory &log, QObject *parent = nullptr);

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

    QString m_app;
    QString m_path;
    const QLoggingCategory &m_log;
    QPointer<QWindow> m_window;
};
