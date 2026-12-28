// For the tests: a Wayland compositor of their own that shows nothing and
// only speaks wlr-output-management, as labwc does, with screens to plug in
// and see what became of; and a session bus with a stand-in for systemd's
// user manager, which says what it was asked to reload.
//
// isolate() points Wayland, the session bus and ~/.config nowhere near the
// computer's own; start() points Wayland here. Both must run before anything
// uses them. The compositor runs in a thread of its own, as a client may
// wait for it.
#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>

class ScreensServer;

class MockScreens : public QObject
{
    Q_OBJECT

public:
    explicit MockScreens(QObject *parent = nullptr);
    ~MockScreens() override;

    static void isolate();
    // False (with why()) if it did not start.
    Q_INVOKABLE bool start();
    // The compositor goes, as when it crashes.
    Q_INVOKABLE void stop();
    QString why() const { return m_why; }
    // What WAYLAND_DISPLAY is for a client of it.
    QString display() const;

    // No screens, and nothing refused or counted; no saved file.
    Q_INVOKABLE void reset();
    // modes: "1920x1080@60000", the first in use; "!" after the screen's
    // own. identity: "make|model|serial", or "" for a screen that says
    // nothing. It is put to the right of the others.
    Q_INVOKABLE void plug(const QString &name, const QString &identity, const QStringList &modes);
    Q_INVOKABLE void unplug(const QString &name);
    // "1920x1080@60000 at 0,0 scale 1.25 transform 1", or "off".
    Q_INVOKABLE QString state(const QString &name) const;
    // Changed by another program: what is one of "scale", "transform", "x",
    // "off".
    Q_INVOKABLE void set(const QString &name, const QString &what, double value);
    // The next configurations are refused.
    Q_INVOKABLE void refuse(int count);
    // Something else changes just before the next ones arrive: they are too
    // late, and cancelled.
    Q_INVOKABLE void outdate(int count);
    // The next ones are applied, but the first screen does not stay where it
    // was put.
    Q_INVOKABLE void pushAside(int count);
    // How many have been applied.
    Q_INVOKABLE int applied() const;
    // The protocol errors made, and there should be none.
    Q_INVOKABLE QString mistakes() const;

    // ~/.config/mfruitos/displays.conf, or "" when there is none.
    Q_INVOKABLE QString saved() const;
    static QString savedPath();

private:
    template<typename What>
    void run(What what) const;

    QTemporaryDir m_dir;
    QThread m_thread;
    ScreensServer *m_server = nullptr;
    QString m_why;
};

// systemd's user manager, on a session bus of the tests' own.
class MockSystemd : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Manager")

public:
    using QObject::QObject;
    ~MockSystemd() override;

    static bool available();
    bool start();

    QStringList asked;

public Q_SLOTS:
    QString ReloadOrRestartUnit(const QString &unit, const QString &mode);

private:
    QTemporaryDir m_dir;
    QProcess m_bus;
};
