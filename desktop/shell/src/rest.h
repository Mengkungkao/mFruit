// Rest: when nobody has touched anything for a while, or at once with Control
// Centre's button, the screens fade to black (RestCover) and turn off. Any
// key, the mouse or a touch ends it. A Raspberry Pi cannot sleep: the
// computer goes on, and so does what runs on it. A video keeps the screen on
// by itself, when its app says so to the compositor.
//
// The compositor counts the time and says when it is over (RestScreens):
// nothing is polled. A screen that is off gets no pictures from the
// compositor, so the shell and the apps draw nothing either.
//
// A virtual screen, which there is for a remote desktop with no monitor,
// never turns off.
#pragma once

#include "restchoices.h"

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

// What Rest asks of the compositor (WaylandRestScreens); the tests have their
// own.
class RestScreens : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // There is a monitor, and the compositor turns it off and says when
    // nobody is there.
    virtual bool canTurnOff() const = 0;
    virtual void turn(bool on) = 0;
    // Says idled() once nobody has touched anything for so long and no video
    // plays, and resumed() after that when someone does. 0 for no more.
    virtual void watch(int milliseconds) = 0;
    // Says quiet() a moment after the last touch, whatever plays, and input()
    // after that at the next one.
    virtual void listen(bool on) = 0;

Q_SIGNALS:
    void idled();
    void resumed();
    void quiet();
    void input();
    // A screen came or went, or canTurnOff() is another.
    void changed();
    // A screen does not turn off or on.
    void failed();
};

class Rest : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Resting is possible.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // The screens are to be black: they fade, or are off.
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    // They are off.
    Q_PROPERTY(bool resting READ resting NOTIFY changed)
    // How long they take to fade, in milliseconds.
    Q_PROPERTY(int fadeTime READ fadeTime NOTIFY fadeTimeChanged)

public:
    // On the compositor (restscreens.cpp).
    static Rest *create(QQmlEngine *, QJSEngine *);
    // Takes the screens over.
    explicit Rest(RestScreens *screens, QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool dark() const { return m_state != State::Awake; }
    bool resting() const { return m_state == State::Off; }
    int fadeTime() const { return m_asked ? askedFade : idleFade; }

    // Now, as the person asked.
    Q_INVOKABLE void now();
    // The computer's button was pressed, which the compositor does not see.
    Q_INVOKABLE void end();

    // Nobody was there: slow enough to say that they are. Asked for: soon.
    static constexpr int idleFade = 3000;
    static constexpr int askedFade = 600;
    // Whoever asked and does not let go of the mouse in this time wants the
    // screen back.
    static constexpr int patience = 5000;

    // Whether a screen of the compositor's is a monitor on a port, which the
    // kernel has in its folder (/sys/class/drm).
    static bool isMonitor(const QString &folder, const QString &name);

Q_SIGNALS:
    void availableChanged();
    void changed();
    // Before the fade starts.
    void fadeTimeChanged();

private:
    enum class State { Awake, Fading, Off };

    void follow();
    void look();
    void fade(bool asked);
    void turnOff();
    void wake(const char *why);

    RestScreens *m_screens;
    RestChoices m_choices;
    QTimer m_fade;
    QTimer m_patience;
    State m_state = State::Awake;
    bool m_available = false;
    // By the button, not by itself.
    bool m_asked = false;
    bool m_quiet = false;
};
