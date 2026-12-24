#include "navigator.h"

#include "logging.h"

using namespace Qt::StringLiterals;

Navigator::Navigator(QObject *parent)
    : QObject(parent)
{
}

void Navigator::setCatalog(Catalog *catalog)
{
    if (catalog == m_catalog)
        return;
    m_catalog = catalog;
    Q_EMIT catalogChanged();
}

QStringList Navigator::path() const
{
    QStringList list;
    for (const Entry &entry : m_stack)
        list.append(entry.item.isEmpty() ? entry.page : entry.page + u'/' + entry.item);
    return list;
}

bool Navigator::open(const QString &page, const QString &item)
{
    if (!m_catalog || !m_catalog->hasPage(page)) {
        qCWarning(lcSettings, "there is no page called \"%s\"", qPrintable(page));
        return false;
    }
    if (!item.isEmpty() && !m_catalog->hasItem(page, item)) {
        qCWarning(lcSettings, "the page \"%s\" has no setting called \"%s\"", qPrintable(page), qPrintable(item));
        return false;
    }
    if (!m_stack.isEmpty() && m_stack.last().page == page) {
        m_stack.last().item = item;
        Q_EMIT changed();
        Q_EMIT highlighted(item);
        report();
        return true;
    }
    m_stack.append({page, item});
    Q_EMIT changed();
    Q_EMIT pushed(page, item);
    report();
    return true;
}

bool Navigator::openPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    const qsizetype slash = trimmed.indexOf(u'/');
    const QString page = slash < 0 ? trimmed : trimmed.left(slash);
    const QString item = slash < 0 ? QString() : trimmed.mid(slash + 1);
    if (page.isEmpty())
        return false;
    home();
    return open(page, item);
}

bool Navigator::back()
{
    if (m_stack.isEmpty())
        return false;
    m_stack.removeLast();
    Q_EMIT changed();
    Q_EMIT popped(1);
    report();
    return true;
}

void Navigator::home()
{
    if (m_stack.isEmpty())
        return;
    const int count = static_cast<int>(m_stack.size());
    m_stack.clear();
    Q_EMIT changed();
    Q_EMIT popped(count);
    report();
}

void Navigator::report() const
{
    if (m_stack.isEmpty())
        qCDebug(lcSettings, "showing the list");
    else if (currentItem().isEmpty())
        qCDebug(lcSettings, "showing %s", qPrintable(currentPage()));
    else
        qCDebug(lcSettings, "showing %s at %s", qPrintable(currentPage()), qPrintable(currentItem()));
}
