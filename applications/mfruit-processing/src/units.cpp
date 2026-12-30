#include "units.h"

using namespace Qt::StringLiterals;

namespace {

bool isUnit(QStringView name)
{
    return name.endsWith(".service"_L1) || name.endsWith(".scope"_L1);
}

// The number in user-1000.slice; -1 for any other name.
int userOf(QStringView slice)
{
    if (!slice.startsWith("user-"_L1) || !slice.endsWith(".slice"_L1))
        return -1;
    bool isNumber = false;
    const int user = slice.sliced(5).chopped(6).toInt(&isNumber);
    return isNumber ? user : -1;
}

// systemd writes a byte that a unit's name cannot have as \x2d.
QString unescape(const QString &text)
{
    const QByteArray in = text.toUtf8();
    QByteArray out;
    for (qsizetype i = 0; i < in.size(); ++i) {
        if (in.at(i) == '\\' && i + 3 < in.size() && in.at(i + 1) == 'x') {
            bool isNumber = false;
            const int byte = in.sliced(i + 2, 2).toInt(&isNumber, 16);
            if (isNumber) {
                out += char(byte);
                i += 3;
                continue;
            }
        }
        out += in.at(i);
    }
    return QString::fromUtf8(out);
}

} // namespace

Units::Unit Units::unitOf(const QString &group)
{
    Unit unit;
    const QStringList parts = group.split(u'/', Qt::SkipEmptyParts);
    QString path;
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const QString &part = parts.at(i);
        path += u'/' + part;
        if (i == 1 && parts.first() == "user.slice"_L1)
            unit.user = userOf(part);
        if (!isUnit(part))
            continue;
        unit.name = part;
        unit.group = path;
        // The first unit is the one: what follows a unit are groups that it
        // made itself. Only the person's systemd has units in it.
        if (!unit.personal && i == 2 && unit.user >= 0 && part == u"user@%1.service"_s.arg(unit.user)) {
            unit.personal = true;
            continue;
        }
        break;
    }
    return unit;
}

QStringList Units::appIds(const QString &unit)
{
    QStringList parts;
    QStringList ordered;
    if (unit.startsWith("app-"_L1) && unit.endsWith(".scope"_L1)) {
        parts = unit.sliced(4).chopped(6).split(u'-');
        // <launcher>-<ID>-<random>; with two parts <ID>-<random> or
        // <launcher>-<ID>, which only the installed apps tell apart.
        if (parts.size() >= 3)
            ordered << parts.takeAt(parts.size() - 2);
    } else if (unit.startsWith("app-"_L1) && unit.endsWith(".service"_L1)) {
        parts = unit.sliced(4).chopped(8).section(u'@', 0, 0).split(u'-');
        // <ID> or <launcher>-<ID>
        ordered << parts.takeLast();
    } else if (unit.startsWith("dbus-"_L1) && unit.endsWith(".service"_L1)) {
        ordered << unit.sliced(5).chopped(8).section(u'@', 0, 0).section(u'-', -1);
    }
    ordered += parts;
    QStringList ids;
    for (const QString &part : std::as_const(ordered)) {
        if (!part.isEmpty())
            ids << unescape(part) + u".desktop"_s;
    }
    return ids;
}
