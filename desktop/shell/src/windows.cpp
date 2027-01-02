#include "windows.h"
#include "apps.h"
#include "displaylogic.h"
#include "logging.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJSEngine>
#include <QScreen>

using namespace Qt::StringLiterals;

ToplevelHandle::ToplevelHandle(struct ::zwlr_foreign_toplevel_handle_v1 *handle)
    : QtWayland::zwlr_foreign_toplevel_handle_v1(handle)
{
    static int lastId = 0;
    m_id = ++lastId;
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

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_output_enter(struct ::wl_output *output)
{
    if (!m_outputs.contains(output))
        m_outputs.append(output);
    Q_EMIT moved();
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_output_leave(struct ::wl_output *output)
{
    m_outputs.removeAll(output);
    Q_EMIT moved();
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_parent(struct ::zwlr_foreign_toplevel_handle_v1 *parent)
{
    m_hasParent = parent;
}

QStringList ToplevelHandle::screens() const
{
    QStringList names;
    for (const QScreen *screen : QGuiApplication::screens()) {
        const auto *wayland = screen->nativeInterface<QNativeInterface::QWaylandScreen>();
        if (wayland && m_outputs.contains(wayland->output()))
            names << screen->name();
    }
    return names;
}

void ToplevelHandle::zwlr_foreign_toplevel_handle_v1_done()
{
    m_fullChanged = m_ready && m_state.maximized != m_pending.maximized;
    // A terminal opened for an app is that app's window from the start, and
    // for as long as it is open.
    if (!m_ready)
        m_inTerminal = Apps::instance()->appIdInTerminal(m_pending.appId, m_pending.title);
    m_state = m_pending;
    if (!m_inTerminal.isEmpty())
        m_state.appId = m_inTerminal;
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
            noteActive(handle);
            noteFull(handle);
            // Out of minimised, for one, on the screen it came to meanwhile.
            if (handle->fillScreen().elsewhere)
                m_moving.start();
            const qsizetype row = m_windows.indexOf(handle);
            if (row < 0) {
                add(handle);
                opened(handle);
                return;
            }
            Q_EMIT dataChanged(index(int(row)), index(int(row)));
            tellChanged();
            updateShowing();
            log();
        });
        connect(handle, &ToplevelHandle::moved, this, [this] { m_moving.start(); });
        connect(handle, &ToplevelHandle::closed, this, [this, handle] { remove(handle); });
    });

    // When a screen goes or is arranged anew, the compositor moves windows
    // more than once. Only where they end up counts.
    m_moving.setSingleShot(true);
    m_moving.setInterval(500);
    connect(&m_moving, &QTimer::timeout, this, &Windows::fillScreens);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this] { m_moving.start(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { m_moving.start(); });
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
    tellChanged();
    updateShowing();
    log();
}

void Windows::updateShowing()
{
    QString active;
    for (const ToplevelHandle *handle : std::as_const(m_windows)) {
        const ToplevelHandle::State &state = handle->state();
        if (state.activated && !state.minimized) {
            active = state.appId;
            break;
        }
    }
    if (active != m_activeAppId) {
        m_activeAppId = active;
        qCDebug(lcWindows).noquote() << "windows: active app" << (active.isEmpty() ? u"none"_s : active);
        Q_EMIT activeAppIdChanged();
    }

    Showing showing = NoWindow;
    for (const ToplevelHandle *handle : std::as_const(m_windows)) {
        const ToplevelHandle::State &state = handle->state();
        if (state.minimized)
            continue;
        if (state.maximized || state.fullscreen) {
            showing = Maximised;
            break;
        }
        showing = Windowed;
    }
    if (showing == m_showing)
        return;
    m_showing = showing;
    static const char *const said[] = {"windows: none shows", "windows: windows show", "windows: a maximised one shows"};
    qCDebug(lcWindows) << said[showing];
    Q_EMIT showingChanged();
}

void Windows::noteActive(ToplevelHandle *handle)
{
    // A window that becomes active goes first. One that is already first
    // stays as it is: its title changing is no new activation.
    if (!handle->state().activated || (handle->recent() > 0 && handle->recent() == m_clock))
        return;
    handle->setRecent(++m_clock);
}

void Windows::noteFull(ToplevelHandle *handle)
{
    // On a built-in screen every app opens in full screen: that says nothing
    // of how it should open on a monitor.
    if (!handle->fullChanged())
        return;
    // Nor does a window of which the screen is not known yet.
    const QStringList screens = handle->screens();
    if (!screens.isEmpty() && std::none_of(screens.cbegin(), screens.cend(), isBuiltIn))
        m_leftFull.note(handle->state().appId, handle->state().maximized);
}

// An app that was left in full screen opens so: its first window does.
// Settings always opens at its own size.
void Windows::opened(ToplevelHandle *handle)
{
    const ToplevelHandle::State &state = handle->state();
    if (state.maximized || state.fullscreen || state.minimized || state.appId == "org.mfruitos.Settings"_L1
        || !m_leftFull.has(state.appId))
        return;
    for (const ToplevelHandle *other : std::as_const(m_windows)) {
        if (other != handle && other->state().appId == state.appId)
            return;
    }
    qCDebug(lcWindows).noquote() << "windows:" << state.appId << "was left in full screen";
    handle->set_maximized();
}

// Windows that came to a built-in screen from another one fill it, as they
// do when they are opened there (FillScreen). Not dialogs, and not Settings,
// which finds its own size on each screen.
void Windows::fillScreens()
{
    for (ToplevelHandle *handle : std::as_const(m_windows)) {
        const ToplevelHandle::State &state = handle->state();
        if (!handle->fillScreen().cameTo(handle->screens(), state.minimized, isBuiltIn) || handle->hasParent()
            || state.maximized || state.fullscreen || state.appId == "org.mfruitos.Settings"_L1)
            continue;
        qCDebug(lcWindows).noquote() << "windows:" << state.appId << "came to" << handle->screens().join(u", "_s)
                                     << "and fills it";
        handle->set_maximized();
    }
}

void Windows::tellChanged()
{
    ++m_revision;
    Q_EMIT windowsChanged();
}

void Windows::remove(ToplevelHandle *handle)
{
    const qsizetype row = m_windows.indexOf(handle);
    if (row >= 0) {
        beginRemoveRows({}, int(row), int(row));
        m_windows.removeAt(row);
        endRemoveRows();
        Q_EMIT countChanged();
        tellChanged();
        updateShowing();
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
    case IdRole: return m_windows.at(index.row())->id();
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
        {IdRole, "windowId"},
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

qsizetype Windows::rowOf(int id) const
{
    for (qsizetype row = 0; row < m_windows.size(); ++row) {
        if (m_windows.at(row)->id() == id)
            return row;
    }
    return -1;
}

void Windows::activateWindow(int id)
{
    activate(int(rowOf(id)));
}

void Windows::closeWindow(int id)
{
    close(int(rowOf(id)));
}

void Windows::minimizeWindow(int id)
{
    minimize(int(rowOf(id)));
}

void Windows::setFullScreen(int id, bool full)
{
    const qsizetype row = rowOf(id);
    if (row < 0)
        return;
    if (full)
        m_windows.at(row)->set_maximized();
    else
        m_windows.at(row)->unset_maximized();
}

QList<OnScreen> Windows::onScreens() const
{
    QList<OnScreen> all;
    all.reserve(m_windows.size());
    for (const ToplevelHandle *w : m_windows) {
        const ToplevelHandle::State &s = w->state();
        all.append({{w->id(), w->recent()}, s.minimized, w->screens(), s.maximized || s.fullscreen});
    }
    return all;
}

Windows::Showing Windows::showingOn(const QString &screen) const
{
    static_assert(int(ShowsNothing) == NoWindow && int(ShowsWindows) == Windowed && int(ShowsFull) == Maximised);
    return Showing(::showingOn(onScreens(), screen));
}

QVariantMap Windows::front(const QString &screen) const
{
    const int id = frontOf(onScreens(), screen);
    if (!id)
        return {};
    const ToplevelHandle::State &s = m_windows.at(rowOf(id))->state();
    return {
        {u"id"_s, id},
        {u"appId"_s, s.appId},
        {u"maximized"_s, s.maximized},
        {u"fullscreen"_s, s.fullscreen},
    };
}

bool Windows::isBuiltIn(const QString &screen)
{
    // For tests: the name of a screen that counts as one.
    static const QString pretended = qEnvironmentVariable("MFRUIT_SHELL_BUILT_IN");
    if (!pretended.isEmpty() && screen == pretended)
        return true;
    DisplayLogic::Screen named;
    named.name = screen;
    return DisplayLogic::isBuiltIn(named);
}

bool Windows::activateApp(const QString &desktopId)
{
    int row = -1;
    for (int i = 0; i < m_windows.size(); ++i) {
        const ToplevelHandle *w = m_windows.at(i);
        if (Apps::instance()->idForAppId(w->state().appId) == desktopId
            && (row < 0 || w->recent() > m_windows.at(row)->recent()))
            row = i;
    }
    if (row < 0)
        return false;
    activate(row);
    return true;
}

QVariantList Windows::recent() const
{
    QList<Recency> order;
    order.reserve(m_windows.size());
    for (const ToplevelHandle *w : m_windows)
        order.append({w->id(), w->recent()});
    QVariantList out;
    for (int id : recentOrder(order)) {
        const ToplevelHandle *w = m_windows.at(rowOf(id));
        const auto &s = w->state();
        out.append(QVariantMap{
            {u"id"_s, id},
            {u"appId"_s, s.appId},
            {u"title"_s, s.title},
            {u"activated"_s, s.activated},
            {u"minimized"_s, s.minimized},
        });
    }
    return out;
}
