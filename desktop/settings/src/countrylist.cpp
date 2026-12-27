#include "countrylist.h"
#include "searchtext.h"
#include <algorithm>

using namespace Qt::StringLiterals;

CountryList::CountryList(QObject *parent)
    : QObject(parent)
    , m_source(Countries::defaultPath())
    , m_countries(Countries::read(m_source))
{
}

void CountryList::setSource(const QString &source)
{
    if (source == m_source)
        return;
    m_source = source;
    m_countries = Countries::read(source);
    Q_EMIT changed();
}

static QVariantMap toMap(const Country &country)
{
    return QVariantMap{{u"code"_s, country.code}, {u"name"_s, country.name}};
}

QVariantList CountryList::countries() const
{
    QVariantList list;
    list.reserve(m_countries.size());
    for (const Country &country : m_countries)
        list.append(toMap(country));
    return list;
}

QVariantList CountryList::matching(const QString &query) const
{
    const QStringList words = SearchText::words(query);
    if (words.isEmpty())
        return countries();
    QVariantList list;
    for (const Country &country : m_countries) {
        const QStringList name = SearchText::words(country.name);
        const auto starts = [&name](const QString &word) {
            return std::any_of(name.cbegin(), name.cend(), [&word](const QString &w) { return w.startsWith(word); });
        };
        const bool code = words.size() == 1 && words.first() == SearchText::fold(country.code);
        if (code || std::all_of(words.cbegin(), words.cend(), starts))
            list.append(toMap(country));
    }
    return list;
}

QString CountryList::name(const QString &code) const
{
    return Countries::name(m_countries, code);
}
