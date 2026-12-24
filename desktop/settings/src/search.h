// Search in Settings: the pages and the settings on them whose titles or
// keywords match what was typed, best first.
//
// Matching ignores case and accents and treats "Wi-Fi", "wi fi" and "wifi"
// alike. Every word typed must begin a word of the title or of a keyword
// (or, three letters or more, be inside one); a setting may also match a
// word with its page's title ("pi ssh"), but not with that alone. A title
// that begins with what was typed comes first, then words of the title,
// then keywords; ties keep the list's order.
#pragma once

#include "catalog.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QtQmlIntegration>

struct SearchResult
{
    QString page;
    QString item;  // empty for the page itself
    QString title;
    QString subtitle;
    QString glyph;
    QString tint;
    int score = 0;
};

namespace SearchText {
// Lower case, without accents.
QString fold(const QString &text);
// The words of a text, folded: runs of letters and digits.
QStringList words(const QString &text);
// The letters and digits alone, folded: "Wi-Fi" is "wifi".
QString compact(const QString &text);
} // namespace SearchText

// What search finds for query in catalog, best first.
QList<SearchResult> searchCatalog(const QList<CatalogPage> &catalog, const QString &query);

class SettingsSearch : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Catalog *catalog READ catalog WRITE setCatalog NOTIFY catalogChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    // Whether something was typed: spaces alone are nothing.
    Q_PROPERTY(bool active READ active NOTIFY queryChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        PageRole = Qt::UserRole + 1,
        ItemRole,
        TitleRole,
        SubtitleRole,
        GlyphRole,
        TintRole,
    };
    Q_ENUM(Role)

    explicit SettingsSearch(QObject *parent = nullptr);

    Catalog *catalog() const { return m_catalog; }
    void setCatalog(Catalog *catalog);
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bool active() const { return !m_query.trimmed().isEmpty(); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // A result as a map with the role names as keys; empty past the end.
    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void catalogChanged();
    void queryChanged();
    void countChanged();

private:
    void update();

    QPointer<Catalog> m_catalog;
    QString m_query;
    QList<SearchResult> m_results;
};
