// The shell on the session bus: org.mfruitos.Shell at /org/mfruitos/Shell,
// interface org.mfruitos.Shell. The compositor's keys reach the shell here;
// for Super on its own labwc runs
//
//     busctl --user call org.mfruitos.Shell /org/mfruitos/Shell org.mfruitos.Shell ToggleSearch
//
// and for Alt+Tab NextWindow, for Super+S ToggleControlCentre and so on. An
// app that has only one window, Settings, asks for it with ShowApp. A
// shell that starts again takes the name over from one that has not quite
// gone.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

class ShellService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Shell")
    // Whether the shell has its name on the session bus.
    Q_PROPERTY(bool registered READ registered CONSTANT)

public:
    static ShellService *create(QQmlEngine *, QJSEngine *);

    bool registered() const { return m_registered; }

    // Whether Alt is held down now, as the compositor last told the shell's
    // focused surface: the app switcher stays open while it is. Not on D-Bus.
    Q_INVOKABLE bool altHeld() const;

public Q_SLOTS:
    // Opens search for apps, or closes it if it is open.
    Q_SCRIPTABLE void ToggleSearch();
    // Alt+Tab and Alt+Shift+Tab: opens the app switcher on the window used
    // before the active one (the one after it, backwards), or moves along
    // while it is open.
    Q_SCRIPTABLE void NextWindow();
    Q_SCRIPTABLE void PreviousWindow();
    // Super+Tab: opens the app switcher until a window is chosen or it is
    // put away, with no Alt to hold; or closes it.
    Q_SCRIPTABLE void ToggleSwitcher();
    // Opens Control Centre, or closes it.
    Q_SCRIPTABLE void ToggleControlCentre();
    // Super+P: opens Control Centre at how the screens work together, or
    // closes it.
    Q_SCRIPTABLE void ToggleScreens();
    // Opens the notifications that came, or closes them.
    Q_SCRIPTABLE void ToggleNotifications();
    // Brings the window of an app forward, and out of minimised, with the
    // keyboard: a Wayland window cannot do that itself. The app is named by
    // its desktop file ID, such as org.mfruitos.Settings.desktop. False if it
    // has no window.
    Q_SCRIPTABLE bool ShowApp(const QString &desktopId);
    // Puts the dock's first apps back, and the apps on the home screen where
    // they were at first: for Settings, which asks the person before.
    Q_SCRIPTABLE void ResetDock();
    Q_SCRIPTABLE void ResetHome();

Q_SIGNALS:
    void toggleSearchRequested();
    // 1 for the next window, -1 for the previous one.
    void switchRequested(int step);
    void toggleSwitcherRequested();
    void toggleControlCentreRequested();
    void toggleScreensRequested();
    void toggleNotificationsRequested();

private:
    explicit ShellService(QObject *parent = nullptr);
    bool m_registered = false;
};
