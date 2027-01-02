// The pages of Settings and the settings on each, from pages.json: what the
// list shows, in its groups, and what search looks through.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>

struct CatalogItem
{
    QString id;
    QString title;
    QStringList keywords;
};

struct CatalogPage
{
    QString id;
    QString title;
    QString glyph;
    QString tint;
    QString summary;
    QStringList keywords;
    QList<CatalogItem> items;
    int section = 0;
    // The page this one is inside; empty for one in the list.
    QString parent;
    // Opened from elsewhere, and found by search, but not in the list.
    bool hidden = false;

    const CatalogItem *item(const QString &id) const;
};

class Catalog : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The groups of the list, in order: each a map with "pages", a list of
    // page maps (id, title, glyph, tint, summary, keywords, items, parent).
    // Pages that are inside another are not among them: see pagesIn; nor are
    // hidden ones, such as the one the account at the top opens.
    Q_PROPERTY(QVariantList sections READ sections NOTIFY loaded)
    // Every page; those inside another come after it.
    Q_PROPERTY(QStringList pageIds READ pageIds NOTIFY loaded)
    // Another pages.json, for tests; the one built in by default.
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY loaded)
    // Why the file could not be read; empty when it was.
    Q_PROPERTY(QString error READ error NOTIFY loaded)

public:
    static constexpr auto builtIn = ":/qt/qml/MFruit/Settings/pages.json";

    explicit Catalog(QObject *parent = nullptr);

    QVariantList sections() const;
    QStringList pageIds() const;
    QString source() const { return m_source; }
    void setSource(const QString &source);
    QString error() const { return m_error; }

    const QList<CatalogPage> &pages() const { return m_pages; }
    const CatalogPage *find(const QString &id) const;

    // The pages inside a page, as maps.
    Q_INVOKABLE QVariantList pagesIn(const QString &parent) const;
    // A page as a map, as in sections; empty if there is none.
    Q_INVOKABLE QVariantMap page(const QString &id) const;
    Q_INVOKABLE bool hasPage(const QString &id) const { return find(id) != nullptr; }
    Q_INVOKABLE bool hasItem(const QString &page, const QString &item) const;

    // Reads pages.json's text; false, with why in error, if it is not right.
    static bool parse(const QByteArray &json, QList<CatalogPage> &pages, QString &error);

Q_SIGNALS:
    void loaded();

private:
    void load();
    static bool parsePage(const QJsonObject &object, int section, const QString &parent, QList<CatalogPage> &pages,
                          QString &error);

    QString m_source = QString::fromLatin1(builtIn);
    QString m_error;
    QList<CatalogPage> m_pages;
};
