#include "rest.h"

#include "logging.h"

#include <QDir>
#include <algorithm>

using namespace Qt::StringLiterals;

Rest::Rest(RestScreens *screens, QObject *parent)
    : QObject(parent)
    , m_screens(screens)
{
    screens->setParent(this);
    m_fade.setSingleShot(true);
    m_patience.setSingleShot(true);
    m_patience.setInterval(patience);
    connect(&m_fade, &QTimer::timeout, this, &Rest::turnOff);
    connect(&m_patience, &QTimer::timeout, this, [this] { wake("somebody is still there"); });

    connect(screens, &RestScreens::idled, this, [this] {
        if (m_state == State::Awake && m_available)
            fade(false);
    });
    connect(screens, &RestScreens::resumed, this, [this] {
        if (m_state == State::Fading && !m_asked)
            wake("somebody is there");
    });
    connect(screens, &RestScreens::quiet, this, [this] {
        m_quiet = true;
        turnOff();
    });
    connect(screens, &RestScreens::input, this, [this] {
        m_quiet = false;
        if (m_state == State::Off)
            wake("somebody is there");
    });
    connect(screens, &RestScreens::changed, this, &Rest::look);
    connect(screens, &RestScreens::failed, this, [this] {
        if (m_state != State::Awake)
            wake("a screen does not turn off");
    });
    connect(&m_choices, &RestChoices::changed, this, &Rest::follow);

    // A shell that ended while they were off left them so.
    screens->turn(true);
    m_available = screens->canTurnOff();
    follow();
}

void Rest::follow()
{
    qCDebug(lcRest) << "rest: after" << m_choices.seconds() << "seconds";
    m_screens->watch(m_choices.seconds() * 1000);
}

// A screen that came is on, and one that went may have been the only one.
void Rest::look()
{
    if (m_state != State::Awake)
        wake("the screens changed");
    const bool available = m_screens->canTurnOff();
    if (available == m_available)
        return;
    m_available = available;
    Q_EMIT availableChanged();
}

void Rest::now()
{
    if (m_state == State::Awake && m_available)
        fade(true);
}

void Rest::end()
{
    if (m_state != State::Awake)
        wake("the computer's button");
}

void Rest::fade(bool asked)
{
    qCInfo(lcRest) << "rest: the screens fade," << (asked ? "asked for" : "nobody is there");
    if (m_asked != asked) {
        m_asked = asked;
        Q_EMIT fadeTimeChanged();
    }
    m_state = State::Fading;
    m_quiet = false;
    m_screens->listen(true);
    m_fade.start(fadeTime());
    Q_EMIT changed();
}

// Once they are black, and the button and the mouse are let go of: that would
// turn them on again.
void Rest::turnOff()
{
    if (m_state != State::Fading || m_fade.isActive())
        return;
    if (!m_quiet) {
        if (!m_patience.isActive())
            m_patience.start();
        return;
    }
    m_patience.stop();
    qCInfo(lcRest) << "rest: the screens are off";
    m_state = State::Off;
    m_screens->turn(false);
    Q_EMIT changed();
}

void Rest::wake(const char *why)
{
    qCInfo(lcRest).noquote() << "rest: over," << why;
    m_fade.stop();
    m_patience.stop();
    m_screens->listen(false);
    if (m_state == State::Off)
        m_screens->turn(true);
    m_state = State::Awake;
    Q_EMIT changed();
}

bool Rest::isMonitor(const QString &folder, const QString &name)
{
    // "card1-HDMI-A-1" is "HDMI-A-1" to the compositor.
    const QStringList ports = QDir(folder).entryList({u"card*"_s}, QDir::Dirs);
    return !name.isEmpty() && std::any_of(ports.begin(), ports.end(), [&name](const QString &port) {
        return port.sliced(port.indexOf(u'-') + 1) == name;
    });
}
