// The open app windows, as the compositor lists them through the
// wlr-foreign-toplevel-management protocol: one row per window, with its app
// ID, title and state, and requests to bring one forward, minimise or close
// it. labwc sends every window when the shell connects, so a restarted shell
// sees the windows that were already open.
#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"

class QQmlEngine;
class QJSEngine;

class ToplevelHandle : public QObject, public QtWayland::zwlr_foreign_toplevel_handle_v1
{
    Q_OBJECT

public:
    explicit ToplevelHandle(struct ::zwlr_foreign_toplevel_handle_v1 *handle);
    ~ToplevelHandle() override;

    struct State
    {
        QString appId;
        QString title;
        bool activated = false;
        bool minimized = false;
        bool maximized = false;
        bool fullscreen = false;
    };
    const State &state() const { return m_state; }
    // The first done event has come: the window is ready to show.
    bool ready() const { return m_ready; }

Q_SIGNALS:
    void changed();
    void closed();

protected:
    void zwlr_foreign_toplevel_handle_v1_title(const QString &title) override;
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &appId) override;
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *state) override;
    void zwlr_foreign_toplevel_handle_v1_done() override;
    void zwlr_foreign_toplevel_handle_v1_closed() override;

private:
    State m_state;
    State m_pending;
    bool m_ready = false;
};

class ToplevelManager : public QWaylandClientExtensionTemplate<ToplevelManager>,
                        public QtWayland::zwlr_foreign_toplevel_manager_v1
{
    Q_OBJECT

public:
    ToplevelManager();

Q_SIGNALS:
    void toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle);

protected:
    void zwlr_foreign_toplevel_manager_v1_toplevel(struct ::zwlr_foreign_toplevel_handle_v1 *handle) override;
    void zwlr_foreign_toplevel_manager_v1_finished() override;
};

class Windows : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Whether the compositor offers the protocol.
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role {
        AppIdRole = Qt::UserRole + 1,
        TitleRole,
        ActivatedRole,
        MinimizedRole,
        MaximizedRole,
        FullscreenRole,
    };
    Q_ENUM(Role)

    static Windows *instance();
    static Windows *create(QQmlEngine *, QJSEngine *);

    bool available() const;
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const ToplevelHandle::State &state(int row) const { return m_windows.at(row)->state(); }

    // Brings the window forward (and out of minimised) and gives it focus.
    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE void minimize(int row);
    Q_INVOKABLE void close(int row);

Q_SIGNALS:
    void availableChanged();
    void countChanged();

private:
    explicit Windows(QObject *parent = nullptr);
    void add(ToplevelHandle *handle);
    void remove(ToplevelHandle *handle);
    void log() const;

    ToplevelManager *m_manager;
    // Windows that have had their first done event, oldest first.
    QList<ToplevelHandle *> m_windows;
};
