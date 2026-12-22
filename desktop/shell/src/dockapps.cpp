#include "dockapps.h"
#include "apps.h"
#include "logging.h"
#include "windows.h"

#include <QJSEngine>
#include <QSettings>
#include <QTimer>

using namespace Qt::StringLiterals;

DockApps::DockApps(QObject *parent)
    : QAbstractListModel(parent)
{
    readSettings();
    Windows *windows = Windows::instance();
    connect(windows, &QAbstractItemModel::rowsInserted, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::rowsRemoved, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::dataChanged, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::modelReset, this, &DockApps::rebuild);
    connect(Apps::instance(), &Apps::changed, this, &DockApps::rebuild);
    rebuild();
}

DockApps *DockApps::create(QQmlEngine *, QJSEngine *)
{
    static DockApps *dock = new DockApps(Windows::instance());
    QJSEngine::setObjectOwnership(dock, QJSEngine::CppOwnership);
    return dock;
}

QStringList DockApps::defaultPinned()
{
    // Raspberry Pi OS's own apps first; the dock leaves out the ones that are
    // not installed.
    return {
        u"pcmanfm.desktop"_s, u"chromium.desktop"_s, u"chromium-browser.desktop"_s, u"firefox-esr.desktop"_s,
        u"lxterminal.desktop"_s, u"org.thonny.Thonny.desktop"_s, u"thonny.desktop"_s, u"geany.desktop"_s,
        u"mousepad.desktop"_s,
    };
}

void DockApps::readSettings()
{
    // ~/.config/mfruitos/shell.conf, then /etc/xdg/mfruitos/shell.conf (the
    // native format's names: IniFormat would read shell.ini).
    QSettings settings(u"mfruitos"_s, u"shell"_s);
    const QVariant value = settings.value(u"Dock/pinned"_s);
    QStringList pinned = value.isValid() ? value.toStringList() : defaultPinned();
    for (QString &id : pinned)
        id = id.trimmed();
    pinned.removeAll(QString());
    pinned.removeDuplicates();
    if (pinned != m_pinned) {
        m_pinned = pinned;
        Q_EMIT pinnedChanged();
    }
}

void DockApps::rebuild()
{
    Apps *apps = Apps::instance();
    Windows *windows = Windows::instance();

    QList<Item> items;
    QHash<QString, qsizetype> byKey;
    for (const QString &id : std::as_const(m_pinned)) {
        const DesktopEntry *e = apps->find(id);
        if (!e || byKey.contains(id))
            continue;
        Item item;
        item.key = item.desktopId = id;
        item.name = e->name;
        item.icon = e->icon;
        item.pinned = true;
        byKey.insert(id, items.size());
        items.append(item);
    }
    for (int row = 0; row < windows->rowCount(); ++row) {
        const auto &w = windows->state(row);
        const QString id = apps->idForAppId(w.appId);
        const QString key = id.isEmpty() ? u"appid:"_s + w.appId : id;
        auto it = byKey.constFind(key);
        if (it == byKey.cend()) {
            Item item;
            item.key = key;
            item.desktopId = id;
            if (const DesktopEntry *e = id.isEmpty() ? nullptr : apps->find(id)) {
                item.name = e->name;
                item.icon = e->icon;
            } else {
                item.name = w.appId.isEmpty() ? w.title : w.appId;
                item.icon = w.appId;
            }
            it = byKey.insert(key, items.size());
            items.append(item);
        }
        Item &item = items[*it];
        item.windows.append(row);
        item.active = item.active || w.activated;
    }
    for (qsizetype i = 0; i < items.size(); ++i)
        items[i].firstUnpinned = !items[i].pinned && (i == 0 || items[i - 1].pinned);

    // An app that was starting has a window now.
    for (Item &item : items) {
        if (!item.windows.isEmpty())
            m_launching.remove(item.key);
        item.launching = m_launching.contains(item.key);
    }

    // The same apps in the same order: say which rows changed, so the dock
    // keeps its icons. Otherwise start again.
    bool sameKeys = items.size() == m_items.size();
    for (qsizetype i = 0; sameKeys && i < items.size(); ++i)
        sameKeys = items[i].key == m_items[i].key;
    if (sameKeys) {
        for (qsizetype i = 0; i < items.size(); ++i) {
            if (items[i] == m_items[i])
                continue;
            m_items[i] = items[i];
            Q_EMIT dataChanged(index(int(i)), index(int(i)));
        }
    } else {
        beginResetModel();
        m_items = items;
        endResetModel();
        Q_EMIT countChanged();
    }

    if (lcDock().isDebugEnabled()) {
        QStringList list;
        for (const Item &item : std::as_const(m_items)) {
            QStringList flags;
            if (item.pinned)
                flags << u"pinned"_s;
            if (!item.windows.isEmpty())
                flags << u"running"_s << QString::number(item.windows.size()) + u" window(s)"_s;
            if (item.active)
                flags << u"active"_s;
            if (item.launching)
                flags << u"launching"_s;
            list << item.key + u" ["_s + flags.join(u' ') + u']';
        }
        qCDebug(lcDock).noquote() << "dock:" << list.join(u", "_s);
    }
}

int DockApps::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant DockApps::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Item &item = m_items.at(index.row());
    switch (role) {
    case KeyRole: return item.key;
    case DesktopIdRole: return item.desktopId;
    case Qt::DisplayRole:
    case NameRole: return item.name;
    case IconRole: return item.icon;
    case PinnedRole: return item.pinned;
    case RunningRole: return !item.windows.isEmpty();
    case WindowCountRole: return int(item.windows.size());
    case ActiveRole: return item.active;
    case LaunchingRole: return item.launching;
    case FirstUnpinnedRole: return item.firstUnpinned;
    default: return {};
    }
}

QHash<int, QByteArray> DockApps::roleNames() const
{
    return {
        {KeyRole, "key"},
        {DesktopIdRole, "desktopId"},
        {NameRole, "name"},
        {IconRole, "iconName"},
        {PinnedRole, "pinned"},
        {RunningRole, "running"},
        {WindowCountRole, "windowCount"},
        {ActiveRole, "active"},
        {LaunchingRole, "launching"},
        {FirstUnpinnedRole, "firstUnpinned"},
    };
}

void DockApps::activate(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    const Item &item = m_items.at(row);
    Windows *windows = Windows::instance();
    if (item.windows.isEmpty()) {
        if (item.desktopId.isEmpty() || item.launching)
            return;
        if (!Apps::instance()->launch(item.desktopId))
            return;
        const QString key = item.key;
        m_launching.insert(key);
        rebuild();
        QTimer::singleShot(10000, this, [this, key] {
            if (m_launching.remove(key))
                rebuild();
        });
        return;
    }
    // Which of its windows has focus: then the next one, else the newest.
    qsizetype focused = -1;
    for (qsizetype i = 0; i < item.windows.size(); ++i)
        if (windows->state(item.windows.at(i)).activated)
            focused = i;
    const int target = focused < 0 ? item.windows.last() : item.windows.at((focused + 1) % item.windows.size());
    windows->activate(target);
}
