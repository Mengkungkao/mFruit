#include "quiethours.h"
#include "logging.h"
#include "notificationchoices.h"
#include "wallclock.h"

#include <QSettings>

using namespace Qt::StringLiterals;

namespace {
const QString doneKey = u"Notifications/quietTime"_s;
const QString turnedOnKey = u"Notifications/quietTurnedOn"_s;
} // namespace

QuietHours::QuietHours(NotificationChoices *choices, const QString &statePath, QObject *parent,
                       std::function<QDateTime()> now)
    : QObject(parent)
    , m_choices(choices)
    , m_statePath(statePath)
    , m_now(std::move(now))
{
    const QSettings state(m_statePath, QSettings::IniFormat);
    m_done = state.value(doneKey).toString();
    m_turnedOn = state.value(turnedOnKey).toBool();
    connect(m_choices, &NotificationChoices::changed, this, &QuietHours::look);
    look();
}

QuietHours::Edge QuietHours::last(const QDateTime &now, int from, int to)
{
    const QDate today = now.date();
    const int minute = now.time().msecsSinceStartOfDay() / 60'000;
    // How long ago each was, on the clock.
    const auto ago = [minute](int at) { return minute >= at ? minute - at : minute - at + 24 * 60; };
    const bool starts = ago(from) < ago(to);
    const int at = starts ? from : to;
    const QDate day = minute >= at ? today : today.addDays(-1);
    return {starts, day.toString(Qt::ISODate) + u'T' + QTime(at / 60, at % 60).toString(u"HH:mm"_s)};
}

void QuietHours::look()
{
    const int from = m_choices->quietFrom();
    const int to = m_choices->quietTo();
    if (!m_choices->quietHours() || from == to) {
        if (m_clock) {
            m_clock->deleteLater();
            m_clock = nullptr;
        }
        if (m_done.isEmpty())
            return;
        // What they turned on goes with them.
        const bool turnedOn = m_turnedOn;
        m_done.clear();
        m_turnedOn = false;
        keep();
        if (turnedOn)
            m_choices->setDoNotDisturb(false);
        return;
    }
    if (!m_clock) {
        m_clock = new WallClock(this);
        connect(m_clock, &WallClock::nowChanged, this, &QuietHours::look);
    }

    const Edge edge = last(m_now(), from, to);
    if (edge.text == m_done)
        return;
    const bool turnOff = !edge.starts && m_turnedOn;
    const bool turnOn = edge.starts && !m_choices->doNotDisturb();
    m_turnedOn = edge.starts && (m_turnedOn || turnOn);
    m_done = edge.text;
    // Kept first: the change below is announced, and comes back here.
    keep();
    if (!turnOn && !turnOff)
        return;
    qCDebug(lcNotifications) << "notifications: quiet hours" << (turnOn ? "begin" : "end");
    m_choices->setDoNotDisturb(turnOn);
}

void QuietHours::keep()
{
    QSettings state(m_statePath, QSettings::IniFormat);
    if (m_done.isEmpty()) {
        state.remove(doneKey);
        state.remove(turnedOnKey);
    } else {
        state.setValue(doneKey, m_done);
        state.setValue(turnedOnKey, m_turnedOn);
    }
}
