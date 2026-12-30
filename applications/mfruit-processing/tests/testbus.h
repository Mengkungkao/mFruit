// For the tests: a private D-Bus bus that plays the system bus or the
// session bus, so that no test reaches the computer's own services. start()
// sets the bus's environment variable: call it before anything uses that
// bus.
#pragma once

#include <QProcess>
#include <QTemporaryDir>

class TestBus
{
public:
    enum Kind { System, Session };
    explicit TestBus(Kind kind);
    ~TestBus();

    // Points both buses nowhere, and GNOME's settings into memory.
    static void isolate();
    // False, with why(), when there is no dbus-daemon.
    bool start();
    QString why() const { return m_why; }
    QString address() const { return m_address; }

private:
    const Kind m_kind;
    QTemporaryDir m_dir;
    QProcess m_daemon;
    QString m_address;
    QString m_why;
};
