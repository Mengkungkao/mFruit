// What the window shows: the list of what runs, the figures of the computer,
// and the details of one app, with Quit and Force Quit.
//
// It looks at the computer every two seconds, on a thread of its own, while
// the window can be seen: watching is set, and the window is not minimised,
// which labwc says. Otherwise it does nothing.
//
// Quit asks the app's windows to close. An app without one that can be found
// gets SIGTERM, and Force Quit is SIGKILL, both sent by the person's own
// systemd to the units of the app (KillUnit), so to every process of it.
#pragma once

#include "activitylist.h"
#include "appwindows.h"
#include "chosen.h"
#include "desktoplook.h"
#include "meter.h"
#include "names.h"
#include "snapshot.h"
#include "tally.h"

#include <QObject>
#include <QThread>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <memory>

class ProcReader;

// Reads on the thread.
class Lookout : public QObject
{
    Q_OBJECT

public:
    explicit Lookout(const QString &root);
    ~Lookout() override;

public Q_SLOTS:
    void look(bool fairMemory);

Q_SIGNALS:
    void looked(const Snapshot &snapshot);

private:
    const QString m_root;
    std::unique_ptr<ProcReader> m_reader;
};

class Activity : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("main.cpp makes it")
    Q_PROPERTY(ActivityList *list READ list CONSTANT)
    Q_PROPERTY(Chosen *chosen READ chosen CONSTANT)
    Q_PROPERTY(Meter *processor READ processor CONSTANT)
    Q_PROPERTY(Meter *memory READ memory CONSTANT)
    Q_PROPERTY(Meter *network READ network CONSTANT)
    Q_PROPERTY(Meter *temperature READ temperature CONSTANT)
    // How the desktop looks (DesktopLook), for the theme; "" when GNOME's
    // settings are not there.
    Q_PROPERTY(bool dark READ dark NOTIFY lookChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY lookChanged)
    // There is something to show.
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    // The window is open.
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)

public:
    // The computer in root (the tests have their own), for the person with
    // this number. windows stays the caller's.
    Activity(const QString &root, int me, AppWindows *windows, QObject *parent = nullptr);
    ~Activity() override;

    ActivityList *list() const { return m_list; }
    Chosen *chosen() const { return m_chosen; }
    Meter *processor() const { return m_processor; }
    Meter *memory() const { return m_memory; }
    Meter *network() const { return m_network; }
    Meter *temperature() const { return m_temperature; }
    bool dark() const { return m_look.dark(); }
    QString accent() const { return m_look.accent(); }
    bool ready() const { return m_ready; }
    bool watching() const { return m_watching; }
    void setWatching(bool watching);

    // Shows the details of the one with this key.
    Q_INVOKABLE void choose(const QString &key);
    Q_INVOKABLE void unchoose();
    // The chosen app.
    Q_INVOKABLE void quit();
    Q_INVOKABLE void forceQuit();

    // Between looks, and between the first two, which the first figures take.
    static int everyMs;
    static int firstMs;

Q_SIGNALS:
    void lookChanged();
    void readyChanged();
    void watchingChanged();
    // The chosen one has ended.
    void ended(const QString &name);
    // It could not be ended: why, in systemd's words.
    void failed(const QString &name, const QString &why);

private:
    void look();
    void take(const Snapshot &snapshot);
    void logList();
    void showFigures(const Snapshot &snapshot);
    void showChosen();
    void followWindow();
    void signalUnits(int signal);

    DesktopLook m_look;
    AppWindows *m_windows;
    Names *m_names;
    Tally m_tally;
    ActivityList *m_list;
    Chosen *m_chosen;
    Meter *m_processor;
    Meter *m_memory;
    Meter *m_network;
    Meter *m_temperature;
    QThread m_thread;
    Lookout *m_lookout;
    QTimer m_timer;
    // The last one, and whether another is on its way.
    Snapshot m_last;
    bool m_looking = false;
    int m_looks = 0;
    bool m_ready = false;
    // The names in the list as they were logged.
    QStringList m_logged;
    bool m_watching = false;
    // Watching, and not minimised.
    bool m_awake = false;
};
