#include "computerlogic.h"

#include <QHash>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace {
// The flags of `vcgencmd get_throttled`: now, and 16 bits up since the start.
constexpr int underVoltage = 0x1;
constexpr int capped = 0x2;
constexpr int throttled = 0x4;
constexpr int softLimit = 0x8;
constexpr int all = underVoltage | capped | throttled | softLimit;

// A value of os-release(5), as a shell would read it.
QString unquoted(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2 && (value.front() == u'"' || value.front() == u'\'') && value.back() == value.front()) {
        const bool escapes = value.front() == u'"';
        value = value.sliced(1, value.size() - 2);
        if (escapes)
            value.replace(QRegularExpression(uR"(\\([\\"$`]))"_s), u"\\1"_s);
    }
    return value;
}
} // namespace

QString ComputerLogic::memoryText(const QByteArray &meminfo)
{
    static const QRegularExpression line(u"^MemTotal:\\s*(\\d+) kB"_s, QRegularExpression::MultilineOption);
    const qint64 kib = line.match(QString::fromLatin1(meminfo)).captured(1).toLongLong();
    if (kib <= 0)
        return {};
    const auto up = [](qint64 value, qint64 step) { return (value + step - 1) / step * step; };
    const qint64 mib = up(kib, 1024) / 1024;
    // Up to the next size that is made: quarters of a gigabyte up to one,
    // then whole ones, and from 16 on every fourth.
    if (up(mib, 256) < 1024)
        return u"%1 MB"_s.arg(up(mib, 256));
    const qint64 gib = up(mib, 1024) / 1024;
    return u"%1 GB"_s.arg(gib > 16 ? up(gib, 4) : gib);
}

QString ComputerLogic::versionText(const QByteArray &release)
{
    QHash<QString, QString> values;
    const QStringList lines = QString::fromUtf8(release).split(u'\n');
    for (const QString &line : lines) {
        const qsizetype equals = line.indexOf(u'=');
        if (equals > 0 && !line.startsWith(u'#'))
            values.insert(line.first(equals).trimmed(), unquoted(line.sliced(equals + 1)));
    }
    const QString version = values.value(u"VERSION"_s);
    return values.value(u"ID"_s) == u"mfruitos"_s && !version.isEmpty() ? version : values.value(u"PRETTY_NAME"_s);
}

QString ComputerLogic::temperatureText(const QByteArray &thousandths)
{
    bool ok;
    const int value = thousandths.trimmed().toInt(&ok);
    if (!ok)
        return {};
    const int degrees = qRound(value / 1000.0);
    return (degrees < 0 ? u"\u2212"_s : QString()) + u"%1 \u00b0C"_s.arg(qAbs(degrees));
}

QString ComputerLogic::throttlingText(int flags)
{
    if (flags < 0)
        return u"Not Available"_s;
    if (flags & all)
        return u"Now"_s;
    return (flags >> 16) & all ? u"Earlier"_s : u"None"_s;
}

QString ComputerLogic::throttlingAdvice(int flags)
{
    if (flags < 0)
        return {};
    const bool now = flags & all;
    const int which = (now ? flags : flags >> 16) & all;
    // A low voltage caps and throttles the processor too: without it, or at
    // the soft temperature limit, it is heat.
    const bool power = which & underVoltage;
    const bool heat = which & softLimit || (which && !power);
    QStringList advice;
    if (power)
        advice += now ? u"The power supply is too weak, which slows this computer down and can make it unreliable. "
                        "Use the one made for this Raspberry Pi."_s
                      : u"The power supply was too weak for this computer at least once since it started. Use the one "
                        "made for this Raspberry Pi."_s;
    if (heat)
        advice += now ? u"This computer is hot, and runs slower to cool down. Give it more air, or a heat sink or "
                        "fan."_s
                      : u"This computer was hot at least once since it started, and ran slower to cool down. Give it "
                        "more air, or a heat sink or fan."_s;
    return advice.join(u' ');
}

QString ComputerLogic::nameProblem(const QString &name)
{
    if (name.isEmpty())
        return u"Enter a name."_s;
    if (name.size() > 63)
        return u"Use at most 63 letters, numbers and hyphens."_s;
    for (const QChar c : name) {
        if (!(c.unicode() < 128 && c.isLetterOrNumber()) && c != u'-')
            return u"Use only letters from a to z, numbers and hyphens, without spaces."_s;
    }
    if (name.front() == u'-' || name.back() == u'-')
        return u"Start and end the name with a letter or a number."_s;
    return {};
}
