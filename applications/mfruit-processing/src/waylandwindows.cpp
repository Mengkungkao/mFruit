#include "waylandwindows.h"

#include "logging.h"

#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"

#include <QtWaylandClient/QWaylandClientExtension>

class WaylandWindows::Handle : public QtWayland::zwlr_foreign_toplevel_handle_v1
{
public:
    Handle(struct ::zwlr_foreign_toplevel_handle_v1 *handle, WaylandWindows *all)
        : QtWayland::zwlr_foreign_toplevel_handle_v1(handle)
        , m_all(all)
    {
        m_pending.id = ++all->m_lastId;
    }
    ~Handle() override { destroy(); }

    const OpenWindow &window() const { return m_window; }

protected:
    void zwlr_foreign_toplevel_handle_v1_title(const QString &title) override { m_pending.title = title; }
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &appId) override { m_pending.appId = appId; }
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *state) override
    {
        m_pending.minimised = false;
        const auto *values = static_cast<const uint32_t *>(state->data);
        for (size_t i = 0; i < state->size / sizeof(uint32_t); ++i)
            m_pending.minimised = m_pending.minimised || values[i] == state_minimized;
    }
    void zwlr_foreign_toplevel_handle_v1_done() override
    {
        m_window = m_pending;
        if (!m_all->m_handles.contains(this))
            m_all->m_handles.append(this);
        Q_EMIT m_all->changed();
    }
    void zwlr_foreign_toplevel_handle_v1_closed() override
    {
        WaylandWindows *all = m_all;
        all->m_handles.removeAll(this);
        delete this;
        Q_EMIT all->changed();
    }

private:
    WaylandWindows *m_all;
    OpenWindow m_window;
    OpenWindow m_pending;
};

class WaylandWindows::Manager : public QWaylandClientExtensionTemplate<Manager>,
                                public QtWayland::zwlr_foreign_toplevel_manager_v1
{
public:
    explicit Manager(WaylandWindows *all)
        : QWaylandClientExtensionTemplate<Manager>(3)
        , m_all(all)
    {
        initialize();
    }

protected:
    void zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle) override
    {
        new Handle(handle, m_all);
    }

private:
    WaylandWindows *m_all;
};

WaylandWindows::WaylandWindows(QObject *parent)
    : AppWindows(parent)
    , m_manager(std::make_unique<Manager>(this))
{
    qCDebug(lcProcessing) << "windows:" << (m_manager->isActive() ? "listed by the compositor" : "not listed");
}

WaylandWindows::~WaylandWindows()
{
    qDeleteAll(m_handles);
}

QList<OpenWindow> WaylandWindows::windows() const
{
    QList<OpenWindow> list;
    list.reserve(m_handles.size());
    for (const Handle *handle : m_handles)
        list << handle->window();
    return list;
}

void WaylandWindows::close(int id)
{
    for (Handle *handle : std::as_const(m_handles)) {
        if (handle->window().id == id) {
            handle->QtWayland::zwlr_foreign_toplevel_handle_v1::close();
            return;
        }
    }
}
