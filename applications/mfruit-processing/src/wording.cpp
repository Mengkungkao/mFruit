#include "wording.h"

#include <QLocale>

using namespace Qt::StringLiterals;

namespace {

// One decimal below ten, none from there on.
QString number(double value)
{
    return QLocale().toString(value, 'f', value < 9.95 && value > 0 ? 1 : 0);
}

QString count(qint64 n, const QString &one, const QString &many)
{
    return n == 1 ? u"1 "_s + one : u"%1 %2"_s.arg(QLocale().toString(n), many);
}

constexpr double megabyte = 1024.0 * 1024.0;
constexpr double gigabyte = 1024.0 * megabyte;

// 1000 MB is "1.0 GB": four digits are hard to compare.
bool inGigabytes(quint64 bytes)
{
    return double(bytes) >= 999.5 * megabyte;
}

} // namespace

QString Wording::percent(double percent)
{
    return (percent < 0.05 ? u"0"_s : number(percent)) + u'%';
}

QString Wording::memory(quint64 bytes)
{
    return inGigabytes(bytes) ? number(double(bytes) / gigabyte) + u" GB"_s : number(double(bytes) / megabyte) + u" MB"_s;
}

QString Wording::memoryOf(quint64 used, quint64 total)
{
    const double unit = inGigabytes(total) ? gigabyte : megabyte;
    return u"%1 of %2 %3"_s.arg(number(double(used) / unit), number(double(total) / unit),
                                inGigabytes(total) ? u"GB"_s : u"MB"_s);
}

QString Wording::rate(double bytesPerSecond)
{
    return bytesPerSecond >= 999500 ? number(bytesPerSecond / 1e6) + u" MB/s"_s : number(bytesPerSecond / 1e3) + u" KB/s"_s;
}

QString Wording::duration(double seconds)
{
    const qint64 minutes = qint64(seconds) / 60;
    const qint64 hours = minutes / 60;
    const qint64 days = hours / 24;
    const auto two = [](const QString &large, qint64 small, const QString &one, const QString &many) {
        return small == 0 ? large : large + u' ' + count(small, one, many);
    };
    if (days > 0)
        return two(count(days, u"day"_s, u"days"_s), hours % 24, u"hour"_s, u"hours"_s);
    if (hours > 0)
        return two(count(hours, u"hour"_s, u"hours"_s), minutes % 60, u"minute"_s, u"minutes"_s);
    return minutes > 0 ? count(minutes, u"minute"_s, u"minutes"_s) : u"Less than a minute"_s;
}
