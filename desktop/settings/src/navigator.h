// Where Settings is: the list at the bottom, and the pages opened on it, the
// last on top. The view follows its signals, sliding a page in from the
// right when one is opened and out when one is left; the command line and
// search open pages through it too. With single, for a list with the page
// beside it, a page that is opened takes the place of the one there; one that
// is inside it (General's Storage) goes over it.
#pragma once

#include "catalog.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QtQmlIntegration>

class Navigator : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Catalog *catalog READ catalog WRITE setCatalog NOTIFY catalogChanged)
    // 1 on the list, 2 on a page opened from it, and so on.
    Q_PROPERTY(int depth READ depth NOTIFY changed)
    // The page on top and the setting asked for on it; empty on the list.
    Q_PROPERTY(QString currentPage READ currentPage NOTIFY changed)
    Q_PROPERTY(QString currentItem READ currentItem NOTIFY changed)
    // The page of the list that the one on top is, or is inside.
    Q_PROPERTY(QString currentRoot READ currentRoot NOTIFY changed)
    // The pages open, from the bottom: "raspberry-pi/i2c" for a setting.
    Q_PROPERTY(QStringList path READ path NOTIFY changed)
    // One page of the list at a time, and no way back from it but to choose
    // another.
    Q_PROPERTY(bool single READ isSingle WRITE setSingle NOTIFY singleChanged)

public:
    explicit Navigator(QObject *parent = nullptr);

    Catalog *catalog() const { return m_catalog; }
    void setCatalog(Catalog *catalog);
    int depth() const { return static_cast<int>(m_stack.size()) + 1; }
    QString currentPage() const { return m_stack.isEmpty() ? QString() : m_stack.last().page; }
    QString currentItem() const { return m_stack.isEmpty() ? QString() : m_stack.last().item; }
    QString currentRoot() const;
    QStringList path() const;
    bool isSingle() const { return m_single; }
    void setSingle(bool single);

    // Opens a page on top, at one of its settings if item is given, or in
    // the place of the one there. A page already on top stays and shows that
    // setting. False, and nothing changes, for a page or setting that does
    // not exist.
    Q_INVOKABLE bool open(const QString &page, const QString &item = QString());
    // "page" or "page/item", as on the command line: from the list.
    Q_INVOKABLE bool openPath(const QString &path);
    // Leaves the page on top; false on the list. With single, only a page
    // that is inside another can be left, for that one.
    Q_INVOKABLE bool back();
    // Back to the list.
    Q_INVOKABLE void home();
    // The page opened last is on the screen: says how long that took.
    Q_INVOKABLE void shown();

Q_SIGNALS:
    void catalogChanged();
    void singleChanged();
    void changed();
    // A page came on top, to show item (or its top).
    void pushed(const QString &page, const QString &item);
    // The top count pages went.
    void popped(int count);
    // The page on top is to show another of its settings.
    void highlighted(const QString &item);

private:
    struct Entry
    {
        QString page;
        QString item;
    };

    void leave(int count);
    void report() const;

    QPointer<Catalog> m_catalog;
    QList<Entry> m_stack;
    QElapsedTimer m_opening;
    bool m_single = false;
};
