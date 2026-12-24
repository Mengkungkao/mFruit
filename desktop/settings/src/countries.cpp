#include "countries.h"
#include "wifilogic.h"

#include <QFile>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace Countries {

QString defaultPath()
{
    return u"/usr/share/zoneinfo/iso3166.tab"_s;
}

QList<Country> read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QList<Country> countries;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        const qsizetype tab = line.indexOf(u'\t');
        if (tab != 2)
            continue;
        const QString code = line.left(2);
        if (!code[0].isUpper() || !code[1].isUpper())
            continue;
        countries.append({code, line.mid(tab + 1).trimmed()});
    }
    std::sort(countries.begin(), countries.end(),
              [](const Country &a, const Country &b) { return WifiLogic::lessByName(a.name, b.name); });
    return countries;
}

QString name(const QList<Country> &countries, const QString &code)
{
    for (const Country &country : countries) {
        if (country.code == code)
            return country.name;
    }
    return code;
}

} // namespace Countries
