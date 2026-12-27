#include "timezones.h"
#include "countries.h"
#include "searchtext.h"
#include "wifilogic.h"

#include <QFile>
#include <QLocale>
#include <QTimeZone>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

const QString utc = u"Etc/UTC"_s;

QString spaced(QString name)
{
    return name.replace(u'_', u' ');
}

QTimeZone zoneCalled(const QString &id)
{
    const QTimeZone zone(id.toLatin1());
    return zone.isValid() ? zone : QTimeZone();
}

} // namespace

TimeZones::TimeZones(QObject *parent)
    : QObject(parent)
{
    setFolder(u"/usr/share/zoneinfo"_s);
}

void TimeZones::setFolder(const QString &folder)
{
    m_places = {{utc, u"UTC"_s, u"Coordinated Universal Time"_s,
                 SearchText::words(u"UTC GMT Coordinated Universal Time Greenwich"_s)}};
    const QList<Country> countries = Countries::read(folder + u"/iso3166.tab"_s);
    QFile file(folder + u"/zone.tab"_s);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    while (!file.atEnd()) {
        // The country's code, where it is, the zone, a comment.
        const QStringList fields = QString::fromUtf8(file.readLine()).trimmed().split(u'\t');
        if (fields[0].startsWith(u'#') || fields.size() < 3)
            continue;
        const QString code = fields[0];
        const QString id = fields[2];
        const QStringList parts = id.split(u'/');
        const QString city = spaced(parts.last());
        QString country = Countries::name(countries, code);
        // "America/Indiana/Knox" says the state; "America/Argentina/Salta"
        // says the country again.
        const QString state = parts.size() > 2 ? spaced(parts[1]) : QString();
        if (!state.isEmpty() && state != country)
            country = state + u", "_s + country;
        // The country by its everyday name too: the database has "Britain
        // (UK)".
        const QString everyday = QLocale::territoryToString(QLocale::codeToTerritory(code));
        const QString america = code == u"US"_s ? u"of America"_s : QString();
        m_places.append({id, city, country,
                         SearchText::words(QStringList{city, country, everyday, america, id}.join(u' '))});
    }
    std::sort(m_places.begin(), m_places.end(),
              [](const Place &a, const Place &b) { return WifiLogic::lessByName(a.city, b.city); });
}

QVariantMap TimeZones::toMap(const Place &place)
{
    return {{u"id"_s, place.id}, {u"city"_s, place.city}, {u"country"_s, place.country}};
}

QVariantMap TimeZones::place(const QString &id) const
{
    if (id.isEmpty())
        return {};
    for (const Place &place : m_places) {
        if (place.id == id)
            return toMap(place);
    }
    // UTC's other names.
    if (id == u"UTC"_s || id == u"Etc/UCT"_s || id == u"Etc/Universal"_s || id == u"Etc/Zulu"_s)
        return place(utc);
    return toMap({id, spaced(id.section(u'/', -1)), QString(), {}});
}

QVariantList TimeZones::matching(const QString &query) const
{
    const QStringList words = SearchText::words(query);
    const auto each = [&words](const Place &place, auto matches) {
        return std::all_of(words.cbegin(), words.cend(), [&](const QString &word) {
            return std::any_of(place.words.cbegin(), place.words.cend(),
                               [&](const QString &w) { return matches(w, word); });
        });
    };
    QVariantList whole;
    QVariantList started;
    for (const Place &place : m_places) {
        if (each(place, [](const QString &a, const QString &b) { return a == b; }))
            whole.append(toMap(place));
        else if (each(place, [](const QString &a, const QString &b) { return a.startsWith(b); }))
            started.append(toMap(place));
    }
    return whole + started;
}

QString TimeZones::offset(const QString &id, const QDateTime &when) const
{
    const QTimeZone zone = zoneCalled(id);
    return zone.isValid() ? offsetText(zone.offsetFromUtc(when)) : QString();
}

QString TimeZones::time(const QString &id, const QDateTime &when, const QString &format) const
{
    const QTimeZone zone = zoneCalled(id);
    return zone.isValid() ? when.toTimeZone(zone).time().toString(format) : QString();
}

QString TimeZones::offsetText(int seconds)
{
    if (seconds == 0)
        return u"GMT"_s;
    const int minutes = qAbs(seconds) / 60;
    QString text = (seconds < 0 ? u"GMT\u2212"_s : u"GMT+"_s) + QString::number(minutes / 60);
    if (minutes % 60 != 0)
        text += u':' + QString::number(minutes % 60).rightJustified(2, u'0');
    return text;
}
