// The sound of a screen on HDMI, brought back when the sound server missed
// it.
//
// PipeWire tries each sound card once, when WirePlumber finds it at the
// login, and leaves out what cannot be opened then. The Raspberry Pi's HDMI
// ports can be opened only while the screen on them says that it takes
// sound. So a screen that was still waking up, or that was plugged in after
// the login, has no sound output until the next login: Settings does not
// list it, and there is nothing to choose.
//
// This looks a moment after the shell starts, and after udev says that a
// screen has come or gone; nothing is polled. When a port can be played to
// and the sound server offers no output for it, it asks systemd to start
// WirePlumber again, which tries the ports again. Sound that is playing stops
// for about a second, so it looks twice first, and leaves it after two
// restarts that did not help.
//
//     ScreenSound {}
#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QSocketNotifier;
struct udev;
struct udev_monitor;

class ScreenSound : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    // An HDMI port, as a sound card.
    struct Port {
        int card = -1; // ALSA's number
        bool listed = false; // The sound server has the card
        bool offered = false; // and an output on it.
        bool playable = false; // It can be opened now: its screen takes sound.
    };
    using Ports = QList<Port>;

    enum class Verdict {
        Fine,
        Wait, // The sound server has not got to every card yet.
        Missing, // A screen takes sound, and it cannot be chosen.
    };
    Q_ENUM(Verdict)

    // How long it waits, in milliseconds.
    struct Waits {
        int start = 5000; // After the shell has started,
        int change = 2000; // after a screen has come or gone,
        int later = 8000; // and once more, for a screen that is slow;
        int retry = 3000; // while the server is not there yet,
        int retries = 5; // so many times;
        int confirm = 2000; // before the look that decides;
        int after = 5000; // after a restart, to see whether it helped;
        int apart = 30000; // and between two restarts.
    };

    // How it sees the ports: called in a thread of its own, as opening a
    // sound card and asking the sound server take time.
    using Look = std::function<Ports()>;
    using Restart = std::function<void()>;

    explicit ScreenSound(QObject *parent = nullptr);
    ScreenSound(Look ports, Restart restart, const Waits &waits, QObject *parent = nullptr);
    ~ScreenSound() override;

    static Verdict judge(const Ports &ports);
    // Whether a card with these profiles has an output to choose. "Off" and
    // "Pro Audio" are there whether the port takes sound or not.
    static bool offers(const QStringList &profiles);

    // A screen has come or gone, or it is another one.
    void screenChanged();

private:
    void watchScreens();
    void look();
    void seen(const Ports &ports);

    Look m_look;
    Restart m_restart;
    Waits m_waits;
    QTimer m_next;
    QTimer m_later;
    bool m_looking = false;
    // Screens came or went during a look: it may have seen the ports as they
    // were.
    bool m_stale = false;
    // The next look was due during this one.
    bool m_again = false;
    int m_waited = 0;
    // The last look found sound missing: the next one decides.
    bool m_missing = false;
    // WirePlumber was started again: the next look tells whether it helped.
    bool m_restarted = false;
    // It did not, for the screens there are.
    bool m_leftAlone = false;
    int m_unhelpful = 0;
    QElapsedTimer m_sinceRestart;

    udev *m_udev = nullptr;
    udev_monitor *m_monitor = nullptr;
    QSocketNotifier *m_notifier = nullptr;
};
