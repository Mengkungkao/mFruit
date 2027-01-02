// Turns Do Not Disturb on and off at the times the person chose on Settings'
// Notifications page (NotificationChoices: quiet-hours, quiet-from,
// quiet-to).
//
// Each time does its work once. In between, Do Not Disturb is the person's:
// switched off during the hours, it stays off, after a restart too, for which
// the last time that was done is kept in ~/.local/state/mfruitos/shell.ini.
// The end of the hours turns it off only if their start turned it on.
//
// A computer that was off, or whose clock was wrong until the network set it
// (a Raspberry Pi 4 has none that runs without power), does the last of the
// times gone by. The status bar's kind of clock (WallClock) says when to
// look: once a minute, and when the clock is set.
#pragma once

#include <QDateTime>
#include <QObject>

#include <functional>

class NotificationChoices;
class WallClock;

class QuietHours : public QObject
{
    Q_OBJECT

public:
    // now is for the tests.
    QuietHours(NotificationChoices *choices, const QString &statePath, QObject *parent = nullptr,
               std::function<QDateTime()> now = [] { return QDateTime::currentDateTime(); });

    // Does what the time asks for.
    void look();

    // The last start or end of the hours at or before a time, both in minutes
    // after midnight and not the same. Public for the tests.
    struct Edge
    {
        bool starts = false;
        // The day and the time on the clock: the same one is the same text,
        // whatever the time zone.
        QString text;
    };
    static Edge last(const QDateTime &now, int from, int to);

private:
    void keep();

    NotificationChoices *m_choices;
    QString m_statePath;
    std::function<QDateTime()> m_now;
    WallClock *m_clock = nullptr;
    // The last one done; empty while there are no hours.
    QString m_done;
    bool m_turnedOn = false;
};
