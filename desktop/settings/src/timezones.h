// The time zones to choose from, for QML: the places of the tz database's
// zone.tab, with their countries from iso3166.tab, and UTC.
//
//     TimeZones { id: zones }
//     ... zones.place("Asia/Kolkata") ({ id, city: "Kolkata", country: "India" }),
//     zones.matching("india"), zones.time("Asia/Kolkata", now, "HH:mm")
#pragma once

#include <QDateTime>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class TimeZones : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit TimeZones(QObject *parent = nullptr);

    // Where the two files are; the tz database's folder by default.
    void setFolder(const QString &folder);

    // The place a zone is named after: { id, city, country }, the country
    // with its state if the name has one; any zone has a city, one that is
    // not in the list an empty country. Empty for "".
    Q_INVOKABLE QVariantMap place(const QString &id) const;
    // The places, by city, with a word starting with each word of query in
    // their city, state, country or zone's name, accents and case not
    // counting, whole words first; all of them for "".
    Q_INVOKABLE QVariantList matching(const QString &query) const;

    // How far a zone is from UTC at a time, "GMT+5:30", and the time there;
    // empty for a zone that is none.
    Q_INVOKABLE QString offset(const QString &id, const QDateTime &when) const;
    Q_INVOKABLE QString time(const QString &id, const QDateTime &when, const QString &format) const;

    static QString offsetText(int seconds);

private:
    struct Place
    {
        QString id;
        QString city;
        QString country;
        QStringList words;
    };

    static QVariantMap toMap(const Place &place);

    QList<Place> m_places;
};
