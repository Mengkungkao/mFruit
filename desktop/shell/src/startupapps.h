// The apps that open at login: the files of ~/.config/autostart (the
// freedesktop.org Desktop Application Autostart Specification), which
// Settings' Startup Apps page and apps themselves write.
//
// They open once the desktop is drawn (begin), one after another, so that
// the desktop is there first and the first of them is not slowed by the
// others; and once a login: the shell may stop and start again meanwhile. A
// mark in its service's runtime folder says they were opened. systemd keeps
// that folder while the service restarts, and removes it when it stops.
//
// The system's own, in /etc/xdg/autostart, are left alone: they are parts of
// other desktops, such as their password prompts, and the session starts
// what it needs of them itself.
//
// An app may add itself. The person hears of it once, in a notification that
// opens the page in Settings.
#pragma once

#include "apps.h"

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class Notifications;
class QQmlEngine;
class QJSEngine;

class StartupApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    static StartupApps *create(QQmlEngine *, QJSEngine *);
    // runtime: the service's folder, or "" when no service runs the shell;
    // then nothing opens.
    StartupApps(Apps *apps, Notifications *notifications, const QString &runtime, QObject *parent = nullptr);

    // The desktop is there.
    Q_INVOKABLE void begin();
    // The time between two apps, in milliseconds, for the tests.
    void setPause(int milliseconds) { m_next.setInterval(milliseconds); }

Q_SIGNALS:
    // Every one has been opened.
    void finished();

private:
    // Those that open at login, by name.
    QList<DesktopEntry> read() const;
    // Tells of those that added themselves since the last look.
    void look();
    void openNext();
    void openSettings() const;

    Apps *m_apps;
    Notifications *m_notifications;
    QString m_runtime;
    QString m_folder;
    QFileSystemWatcher m_watcher;
    QTimer m_look;
    QTimer m_next;
    QList<DesktopEntry> m_waiting;
    QList<uint> m_told;
    bool m_begun = false;
};
