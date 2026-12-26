// The time, for a clock that shows hours and minutes, and how it is written:
//
//     WallClock { id: clock }
//     ... Qt.formatTime(clock.now, clock.timeFormat)
//
// now is read again once a minute, and at once when the clock is set or the
// time zone changes: the kernel's timer wakes for the one (timerfd), and
// /etc/localtime, a link to the zone, is looked at for the other. Nothing is
// polled.
//
// The time is written as the region does, until the person chooses 12 or 24
// hours, in GNOME's settings (org.gnome.desktop.interface clock-format),
// which other apps follow too.
#pragma once

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QSocketNotifier>
#include <QtQml/qqmlregistration.h>

#include <optional>

class WallClock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QDateTime now READ now NOTIFY nowChanged)
    // The time zone's name in the tz database, "Europe/London"; empty when
    // the computer has none.
    Q_PROPERTY(QString zone READ zone NOTIFY zoneChanged)
    // For Qt.formatTime: hours and minutes, no seconds.
    Q_PROPERTY(QString timeFormat READ timeFormat NOTIFY timeFormatChanged)
    Q_PROPERTY(bool twentyFourHour READ twentyFourHour NOTIFY timeFormatChanged)
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool canChooseFormat READ canChooseFormat CONSTANT)

public:
    explicit WallClock(QObject *parent = nullptr);
    // For the tests: another link, and what wakes it (-1 for nothing), which
    // it closes.
    WallClock(const QString &localtime, int timer, QObject *parent = nullptr);
    ~WallClock() override;

    QDateTime now() const { return m_now; }
    QString zone() const { return m_zone; }
    QString timeFormat() const { return m_timeFormat; }
    bool twentyFourHour() const;
    bool canChooseFormat() const { return m_interface != nullptr; }
    // The kernel's timer is set for the next minute.
    bool ticking() const { return m_ticking; }

    Q_INVOKABLE void setTwentyFourHour(bool on);

    // The rules, public for the tests.
    // A region's time format (QLocale's, short) without seconds, in 12 or 24
    // hours if that was chosen.
    static QString format(const QString &regional, std::optional<bool> twentyFourHour);
    // When the minute after this one starts; both in milliseconds since 1970.
    static qint64 nextMinute(qint64 now);

Q_SIGNALS:
    void nowChanged();
    void zoneChanged();
    void timeFormatChanged();

private:
    void look();
    void wake();
    void arm();
    void readZone();
    void readFormat();

    QString m_localtime;
    int m_timer;
    bool m_ticking = false;
    QDateTime m_now;
    QString m_zone;
    QString m_timeFormat;
    QFileSystemWatcher m_folder;
    // GSettings, as an opaque pointer: GLib's headers stay out of this one.
    void *m_interface = nullptr;
};
