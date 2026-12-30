// What runs, for the list: in the order that was chosen, only the apps or
// everything, and what a search finds. A row stays the same row while the
// numbers change and while it moves, so that the list on the screen keeps its
// place and can show the move.
//
// An app that does next to nothing uses 0% at one look and 1% at the next. By
// those figures its row would move every few seconds, so the order goes by
// figures that only follow a clear change.
//
// While steady is set the rows stay where they are, whatever their numbers:
// a row that jumps away cannot be clicked.
#pragma once

#include "tally.h"

#include <QAbstractListModel>
#include <QHash>
#include <QtQml/qqmlregistration.h>

class ActivityList : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Activity has them")
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(Column column READ column NOTIFY orderChanged)
    Q_PROPERTY(bool descending READ descending NOTIFY orderChanged)
    // Not only the apps.
    Q_PROPERTY(bool everything READ everything WRITE setEverything NOTIFY everythingChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    // How many more a search would find in everything.
    Q_PROPERTY(int others READ others NOTIFY othersChanged)
    Q_PROPERTY(bool steady READ steady WRITE setSteady NOTIFY steadyChanged)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        NameRole,
        IconRole,
        GlyphRole,
        WhoRole,
        CpuTextRole,
        MemoryTextRole,
        BusyRole,
        PidRole,
    };
    enum Column {
        Name,
        Who,
        Processor,
        Memory,
    };
    Q_ENUM(Column)

    explicit ActivityList(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Column column() const { return m_column; }
    bool descending() const { return m_descending; }
    bool everything() const { return m_everything; }
    void setEverything(bool everything);
    QString search() const { return m_search; }
    void setSearch(const QString &search);
    int others() const { return m_others; }
    bool steady() const { return m_steady; }
    void setSteady(bool steady);

    // What a click on a heading does: orders by it, the largest or the first
    // letter first; clicked again, the other way round.
    Q_INVOKABLE void orderBy(ActivityList::Column column);
    // The row with this key, or -1; and the key of a row, or "".
    Q_INVOKABLE int rowOf(const QString &key) const;
    Q_INVOKABLE QString keyAt(int row) const;

    // What there is now.
    void update(const QList<Entry> &entries);
    const Entry *entry(const QString &key) const;

Q_SIGNALS:
    void countChanged();
    void orderChanged();
    void everythingChanged();
    void searchChanged();
    void othersChanged();
    void steadyChanged();

private:
    // The figures that an entry has its place by.
    struct Weight
    {
        int cpu = 0;
        quint64 memory = 0;
    };

    // Lets the weights follow the figures of m_all: afresh all of them, not
    // only those that are clearly different.
    void weigh(bool afresh);
    bool before(const Entry &a, const Entry &b) const;
    bool found(const Entry &entry) const;
    // Makes the rows those of m_all that belong there, in their order; keep
    // leaves the rows that stay where they are.
    void arrange(bool keep);

    QList<Entry> m_all;
    QList<Entry> m_rows;
    QHash<QString, Weight> m_weights;
    Column m_column = Processor;
    bool m_descending = true;
    bool m_everything = false;
    QString m_search;
    QStringList m_words;
    int m_others = 0;
    bool m_steady = false;
};
