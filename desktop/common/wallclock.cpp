// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "wallclock.h"

#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>

#include <cerrno>
#include <cstring>
#include <sys/timerfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace GnomeSettings;

namespace {

constexpr const char *clockFormat = "clock-format";
constexpr qint64 minute = 60'000;

// What is between quotes in a time format is text, not hours or minutes:
// change is called with each part that is not.
template<typename Change>
QString outsideQuotes(const QString &format, Change change)
{
    QStringList parts = format.split(u'\'');
    for (qsizetype i = 0; i < parts.size(); i += 2)
        parts[i] = change(parts[i]);
    return parts.join(u'\'');
}

bool hasAmPm(const QString &format)
{
    bool found = false;
    outsideQuotes(format, [&found](const QString &part) {
        found = found || part.contains(u'a', Qt::CaseInsensitive);
        return part;
    });
    return found;
}

} // namespace

WallClock::WallClock(QObject *parent)
    : WallClock(u"/etc/localtime"_s, timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC), parent)
{
    // Only the kernel's own timer takes a time to wake at.
    arm();
}

WallClock::WallClock(const QString &localtime, int timer, QObject *parent)
    : QObject(parent)
    , m_localtime(localtime)
    , m_timer(timer)
    , m_now(QDateTime::currentDateTime())
    , m_interface(open("org.gnome.desktop.interface", {clockFormat}))
{
    if (m_timer >= 0) {
        auto *notifier = new QSocketNotifier(m_timer, QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, &WallClock::wake);
    }
    readZone();
    // The folder: the link itself is replaced, not written to.
    m_folder.addPath(QFileInfo(m_localtime).path());
    connect(&m_folder, &QFileSystemWatcher::directoryChanged, this, &WallClock::readZone);
    readFormat();
    if (m_interface)
        g_signal_connect(gsettings(m_interface), "changed::clock-format",
                         G_CALLBACK(+[](GSettings *, gchar *, gpointer self) {
                             static_cast<WallClock *>(self)->readFormat();
                         }),
                         this);
}

WallClock::~WallClock()
{
    if (m_interface) {
        g_signal_handlers_disconnect_by_data(gsettings(m_interface), this);
        g_object_unref(gsettings(m_interface));
    }
    if (m_timer >= 0)
        close(m_timer);
}

void WallClock::look()
{
    m_now = QDateTime::currentDateTime();
    Q_EMIT nowChanged();
}

void WallClock::wake()
{
    // How often it went off, or ECANCELED: the clock was set. Either way the
    // time is another, and the next minute too.
    quint64 times = 0;
    if (read(m_timer, &times, sizeof times) < 0 && errno != ECANCELED)
        return;
    look();
    if (m_ticking)
        arm();
}

void WallClock::arm()
{
    // At a time of the clock, not after a while: so it is right after the
    // computer slept too.
    const qint64 at = nextMinute(QDateTime::currentMSecsSinceEpoch());
    itimerspec spec{};
    spec.it_value.tv_sec = time_t(at / 1000);
    m_ticking = m_timer >= 0
                && timerfd_settime(m_timer, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &spec, nullptr) == 0;
    if (!m_ticking)
        qWarning("clock: no timer (%s): the time shown will not follow", std::strerror(errno));
}

qint64 WallClock::nextMinute(qint64 now)
{
    const qint64 into = now % minute;
    return now - (into < 0 ? into + minute : into) + minute;
}

void WallClock::readZone()
{
    // "/usr/share/zoneinfo/Europe/London", or from ".." on.
    const QString target = QFile::symLinkTarget(m_localtime);
    const QString folder = u"/zoneinfo/"_s;
    const qsizetype at = target.indexOf(folder);
    // Not there for a moment, while a program puts the new one in place.
    if (at < 0)
        return;
    const QString zone = target.mid(at + folder.size());
    if (zone == m_zone)
        return;
    m_zone = zone;
    Q_EMIT zoneChanged();
    look();
}

void WallClock::readFormat()
{
    std::optional<bool> twentyFourHour;
    if (isChosen(m_interface, clockFormat))
        twentyFourHour = getString(m_interface, clockFormat) == u"24h"_s;
    const QString now = format(QLocale().timeFormat(QLocale::ShortFormat), twentyFourHour);
    if (now == m_timeFormat)
        return;
    m_timeFormat = now;
    Q_EMIT timeFormatChanged();
}

bool WallClock::twentyFourHour() const
{
    return !hasAmPm(m_timeFormat);
}

void WallClock::setTwentyFourHour(bool on)
{
    setString(m_interface, clockFormat, on ? u"24h"_s : u"12h"_s);
}

QString WallClock::format(const QString &regional, std::optional<bool> twentyFourHour)
{
    static const QRegularExpression seconds(u"[:.]ss?"_s);
    static const QRegularExpression amPm(u"\\s*a[p]?\\s*"_s, QRegularExpression::CaseInsensitiveOption
                                                                | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression hours(u"h+"_s, QRegularExpression::CaseInsensitiveOption);
    const QString plain = outsideQuotes(regional, [](QString part) { return part.remove(seconds); });
    if (!twentyFourHour || *twentyFourHour != hasAmPm(plain))
        return plain;
    if (*twentyFourHour)
        return outsideQuotes(plain, [](QString part) { return part.remove(amPm).replace(hours, u"HH"_s); });
    return outsideQuotes(plain, [](QString part) { return part.replace(hours, u"h"_s); }) + u" AP"_s;
}
