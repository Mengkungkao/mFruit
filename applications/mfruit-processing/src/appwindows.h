// The open windows of all apps: which there are, and asking one to close. The
// program has the compositor's (waylandwindows.h); the tests have their own.
#pragma once

#include "directory.h"

#include <QList>
#include <QObject>

struct OpenWindow
{
    int id = 0;
    // The Wayland app ID, or an X11 window's class.
    QString appId;
    QString title;
    bool minimised = false;
};

class AppWindows : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    virtual QList<OpenWindow> windows() const = 0;
    // As its close button does: the app may ask first, to save work.
    virtual void close(int id) = 0;

    // The windows of an app, by its desktop file. An app that runs in a
    // terminal has the terminal's window, which has the app's name for its
    // title: the shell opens it so.
    static QList<int> of(const QString &id, const QList<OpenWindow> &windows, const Directory &directory);

Q_SIGNALS:
    void changed();
};
