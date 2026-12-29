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

void Navigator::setSingle(bool single)
{
    if (single == m_single)
        return;
    m_single = single;
    Q_EMIT singleChanged();
}

QString Navigator::currentRoot() const
{
    const CatalogPage *page = m_catalog ? m_catalog->find(currentPage()) : nullptr;
    return page && !page->parent.isEmpty() ? page->parent : currentPage();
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
    // The page this one is over, chosen in the list beside it.
    if (m_single && m_stack.size() > 1 && m_stack.first().page == page)
        leave(static_cast<int>(m_stack.size()) - 1);
    if (!m_stack.isEmpty() && m_stack.last().page == page) {
        m_stack.last().item = item;
        Q_EMIT changed();
        Q_EMIT highlighted(item);
        report();
        return true;
    }
    m_opening.start();
    // Side by side, only the page it is inside stays, under it.
    const QString around = m_catalog->find(page)->parent;
    const bool inside = !around.isEmpty() && !m_stack.isEmpty() && m_stack.first().page == around;
    const int instead = m_single ? static_cast<int>(m_stack.size()) - (inside ? 1 : 0) : 0;
    m_stack.resize(m_stack.size() - instead);
    m_stack.append({page, item});
    Q_EMIT changed();
    if (instead > 0)
        Q_EMIT popped(instead);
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
    if (!m_single)
        home();
    return open(page, item);
}

bool Navigator::back()
{
    if (m_stack.isEmpty())
        return false;
    if (m_single && m_stack.size() == 1)
        return currentRoot() != currentPage() && open(currentRoot());
    leave(1);
    report();
    return true;
}

void Navigator::leave(int count)
{
    m_stack.resize(m_stack.size() - count);
    Q_EMIT changed();
    Q_EMIT popped(count);
}

void Navigator::home()
{
    if (m_stack.isEmpty())
        return;
    leave(static_cast<int>(m_stack.size()));
    report();
}

void Navigator::shown()
{
    if (!m_opening.isValid())
        return;
    if (!m_stack.isEmpty())
        qCDebug(lcSettings, "showed %s after %lld ms", qPrintable(currentPage()), m_opening.elapsed());
    m_opening.invalidate();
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
