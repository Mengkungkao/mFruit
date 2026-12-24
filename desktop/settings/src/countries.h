// The countries a Wi-Fi radio can be set for: those of the tz database's
// iso3166.tab, as raspi-config lists them, sorted by name.
#pragma once

#include <QList>
#include <QString>

struct Country {
    QString code;
    QString name;
};

namespace Countries {

// The file the tz database (tzdata) installs.
QString defaultPath();
// The countries in a file in iso3166.tab's form ("AU<tab>Australia" a
// line, # for comments); none if it cannot be read.
QList<Country> read(const QString &path = defaultPath());
// The name for a code, or the code itself when the list does not have it.
QString name(const QList<Country> &countries, const QString &code);

} // namespace Countries
