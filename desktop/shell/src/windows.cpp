#include "windows.h"
#include "logging.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJSEngine>

using namespace Qt::StringLiterals;

ToplevelHandle::ToplevelHandle(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
    : QtWayland::zwlr_foreign_toplevel_handle_v1(handle)
{
}

ToplevelHandle::~ToplevelHandle()
{
    destroy();
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_title(const QString &title)
{
    m_pending.title = title;
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_app_id(const QString &appId)
{
    m_pending.appId = appId;
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_state(wl_array *state)
{
    m_pending.activated = m_pending.minimized = m_pending.maximized = m_pending.fullscreen = false;
    const auto *values = static_cast<const uint32_t *>(state->data);
    for (size_t i = 0; i < state->size / sizeof(uint32_t); ++i) {
        switch (values[i]) {
        case state_activated: m_pending.activated = true; break;
        case state_minimized: m_pending.minimized = true; break;
        case state_maximized: m_pending.maximized = true; break;
        case state_fullscreen: m_pending.fullscreen = true; break;
        default: break;
        }
    }
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_done()
{
    m_state = m_pending;
    m_ready = true;
    Q_EMIT changed();
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_closed()
{
    Q_EMIT closed();
}

ToplevelManager::ToplevelManager()
    : QWaylandClientExtensionTemplate<ToplevelManager>(3)
{
    initialize();
}

void ToplevelManager::zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
{
    Q_EMIT toplevel(handle);
}

void ToplevelManager::zwlr_foreign_toplevel_manager_v1_finished()
{
    qCWarning(lcWindows) << "the compositor stopped sending windows";
}

Windows::Windows(QObject *parent)
    : QAbstractListModel(parent)
    , m_manager(new ToplevelManager)
{
    m_manager->setParent(this);
    // initialize() binds the manager at once when the compositor offers it,
    // before this can connect to activeChanged: say so here too.
    qCDebug(lcWindows) << "windows: foreign toplevel manager" << (m_manager->isActive() ? "bound" : "not offered");
    connect(m_manager, &ToplevelManager::activeChanged, this, [this] {
        qCDebug(lcWindows) << "windows: foreign toplevel manager" << (m_manager->isActive() ? "bound" : "gone");
        Q_EMIT availableChanged();
    });
    connect(m_manager, &ToplevelManager::toplevel, this, [this](struct ::zwlr_foreign_toplevel_handle_v1 *h) {
        auto *handle = new ToplevelHandle(h);
        handle->setParent(this);
        connect(handle, &ToplevelHandle::changed, this, [this, handle] {
            const qsizetype row = m_windows.indexOf(handle);
            if (row < 0) {
                add(handle);
                return;
            }
            Q_EMIT dataChanged(index(int(row)), index(int(row)));
            log();
        });
        connect(handle, &ToplevelHandle::closed, this, [this, handle] { remove(handle); });
    });
}

Windows *Windows::instance()
{
    static Windows *windows = new Windows(QCoreApplication::instance());
    return windows;
}

Windows *Windows::create(QQmlEngine *, QJSEngine *)
{
    Windows *windows = instance();
    QJSEngine::setObjectOwnership(windows, QJSEngine::CppOwnership);
    return windows;
}

bool Windows::available() const
{
    return m_manager->isActive();
}

void Windows::add(ToplevelHandle *handle)
{
    const int row = int(m_windows.size());
    beginInsertRows({}, row, row);
    m_windows.append(handle);
    endInsertRows();
    Q_EMIT countChanged();
    log();
}

void Windows::remove(ToplevelHandle *handle)
{
    const qsizetype row = m_windows.indexOf(handle);
    if (row >= 0) {
        beginRemoveRows({}, int(row), int(row));
        m_windows.removeAt(row);
        endRemoveRows();
        Q_EMIT countChanged();
        log();
    }
    handle->deleteLater();
}

void Windows::log() const
{
    if (!lcWindows().isDebugEnabled())
        return;
    QStringList list;
    for (const ToplevelHandle *w : m_windows) {
        const auto &s = w->state();
        list << s.appId + (s.activated ? u" (active)"_s : QString()) + (s.minimized ? u" (minimised)"_s : QString())
                    + (s.maximized ? u" (maximised)"_s : QString());
    }
    qCDebug(lcWindows).noquote() << "windows:" << list.join(u", "_s);
}

int Windows::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_windows.size());
}

QVariant Windows::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const auto &s = m_windows.at(index.row())->state();
    switch (role) {
    case AppIdRole: return s.appId;
    case Qt::DisplayRole:
    case TitleRole: return s.title;
    case ActivatedRole: return s.activated;
    case MinimizedRole: return s.minimized;
    case MaximizedRole: return s.maximized;
    case FullscreenRole: return s.fullscreen;
    default: return {};
    }
}

QHash<int, QByteArray> Windows::roleNames() const
{
    return {
        {AppIdRole, "appId"},
        {TitleRole, "title"},
        {ActivatedRole, "activated"},
        {MinimizedRole, "minimized"},
        {MaximizedRole, "maximized"},
        {FullscreenRole, "fullscreen"},
    };
}

void Windows::activate(int row)
{
    if (row < 0 || row >= m_windows.size())
        return;
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    wl_seat *seat = wayland ? wayland->lastInputSeat() : nullptr;
    if (!seat && wayland)
        seat = wayland->seat();
    if (!seat) {
        qCWarning(lcWindows) << "cannot bring a window forward: no seat";
        return;
    }
    ToplevelHandle *w = m_windows.at(row);
    if (w->state().minimized)
        w->unset_minimized();
    w->activate(seat);
}

void Windows::minimize(int row)
{
    if (row >= 0 && row < m_windows.size())
        m_windows.at(row)->set_minimized();
}

void Windows::close(int row)
{
    if (row >= 0 && row < m_windows.size())
        m_windows.at(row)->QtWayland::zwlr_foreign_toplevel_handle_v1::close();
}
