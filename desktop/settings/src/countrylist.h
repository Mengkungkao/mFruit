// The countries a Wi-Fi radio can be set for, for QML: those of the tz
// database's iso3166.tab, as raspi-config lists them, sorted by name.
//
//     CountryList { id: countries }
//     ... countries.countries (each { code, name }), countries.name("AU"),
//     countries.matching("united")
#pragma once

#include "countries.h"

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class CountryList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The file to read; the tz database's by default.
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(QVariantList countries READ countries NOTIFY changed)

public:
    explicit CountryList(QObject *parent = nullptr);

    QString source() const { return m_source; }
    void setSource(const QString &source);
    QVariantList countries() const;

    // The name of the country with the code, or the code when it has none.
    Q_INVOKABLE QString name(const QString &code) const;
    // The countries with a word in their name starting with each word of
    // query, or whose code is query, accents and case not counting; all
    // of them for "".
    Q_INVOKABLE QVariantList matching(const QString &query) const;

Q_SIGNALS:
    void changed();

private:
    QString m_source;
    QList<Country> m_countries;
};
