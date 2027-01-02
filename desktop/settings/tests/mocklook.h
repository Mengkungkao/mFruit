// How the desktop looks, for the tests alone: GNOME's settings in memory
// (from desktop/common/tests/schemas), and folders of the tests' own with
// two drawings and some pictures, so that nothing reaches the settings or
// the files of whoever runs the tests.
#pragma once

#include "accesschoices.h"
#include "deskchoices.h"
#include "inputchoices.h"
#include "desktoplook.h"
#include "notificationchoices.h"

#include <QObject>
#include <QUrl>

class MockLook : public QObject
{
    Q_OBJECT

public:
    // Before the application is made, and before anything reads a setting.
    // configHome is the tests' XDG_CONFIG_HOME, if they have one already.
    static void isolate(const QString &configHome = {});

    explicit MockLook(QObject *parent = nullptr);

    // As mFruit OS comes: light, orange, the gradient, no own picture, and
    // nothing chosen for accessibility, the mouse, the keyboard or the
    // notifications, the dock and the windows, and no app that has sent one.
    Q_INVOKABLE void reset();

    // What the settings say, and changing them as another program would.
    Q_INVOKABLE bool dark() const { return m_look.dark(); }
    Q_INVOKABLE void setDark(bool dark) { m_look.setDark(dark); }
    Q_INVOKABLE QString accent() const { return m_look.accent(); }
    Q_INVOKABLE void setAccent(const QString &accent) { m_look.setAccent(accent); }
    Q_INVOKABLE QUrl wallpaper(bool dark) const { return m_look.wallpaper(dark); }
    Q_INVOKABLE void setWallpaper(const QUrl &light, const QUrl &dark) { m_look.setWallpaper(light, dark); }

    // A file of a drawing: "hills-light.svg".
    Q_INVOKABLE QUrl drawing(const QString &file) const;
    // A picture of the person's: "photo.png", 400 by 300 and red. text.png
    // is none.
    Q_INVOKABLE QUrl picture(const QString &file) const;
    // More pictures there, of all colours, and the folder Holiday with two.
    Q_INVOKABLE void makeAlbum() const;
    // Where those are: the person's Pictures folder.
    QString folder() const;
    // The copies Settings keeps.
    Q_INVOKABLE QStringList copies() const;
    // A desktop file with this name, and an app that has sent a notification.
    Q_INVOKABLE void installApp(const QString &id, const QString &name);
    // An app that opens at login by its own doing, and what its file says.
    Q_INVOKABLE void addStartupApp(const QString &id, const QString &name);
    Q_INVOKABLE QString startupFile(const QString &id) const;
    // Apps for the Default Apps page, there from the start: Web and Surf open
    // links, and Web pictures too; Files opens folders. Which one opens a type.
    Q_INVOKABLE QString opens(const QString &type) const;
    Q_INVOKABLE void addNotifyingApp(const QString &id) { m_notifications.add(id); }

private:
    DesktopLook m_look;
    AccessChoices m_access;
    InputChoices m_input;
    NotificationChoices m_notifications;
    DeskChoices m_desk;
};
