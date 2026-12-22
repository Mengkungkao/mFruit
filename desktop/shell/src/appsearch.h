// Search for apps: by name, and by what their .desktop files say of them
// (generic name, keywords, program, categories, comment). Each word typed
// has to begin a word of one of those, or be part of the name; case and
// accents do not count. The best matches come first: the name before the
// rest, the start of a word before the middle.
//
//     AppSearch { id: search; query: field.text; limit: 8 }
//
// The apps are the ones the home screen and the dock can show: installed,
// meant for this desktop and not NoDisplay. They are read again when Apps
// reads the .desktop files again.
#pragma once

#include <QAbstractListModel>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

struct DesktopEntry;

class AppSearch : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY limitChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        DesktopIdRole = Qt::UserRole + 1,
        NameRole,
        // The generic name ("Web Browser"), or else the comment.
        SubtitleRole,
        IconRole,
    };
    Q_ENUM(Role)

    // What is searched of an app, folded.
    struct Candidate
    {
        QString id;
        QString name;
        QString subtitle;
        QString icon;
        QString foldedName;
        QStringList nameWords;
        QStringList genericWords;
        QStringList keywordWords;
        QStringList programWords;
        QStringList categoryWords;
        QStringList commentWords;
    };

    explicit AppSearch(QObject *parent = nullptr);

    QString query() const { return m_query; }
    void setQuery(const QString &query);
    int limit() const { return m_limit; }
    void setLimit(int limit);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QString desktopIdAt(int row) const;

    // Lower case, without accents: "Éditeur" -> "editeur".
    static QString fold(const QString &text);
    // The words of a text, folded; CamelCase is split ("TextEditor").
    static QStringList words(const QString &text);
    static Candidate candidate(const DesktopEntry &entry);
    // How well the app matches every word of the query; 0 if one does not.
    static int score(const Candidate &candidate, const QStringList &queryWords);

Q_SIGNALS:
    void queryChanged();
    void limitChanged();
    void countChanged();

private:
    void readApps();
    void update();
    void apply(const QList<qsizetype> &next);

    QString m_query;
    int m_limit = 20;
    QList<Candidate> m_candidates;
    QList<qsizetype> m_results; // indices into m_candidates
};
