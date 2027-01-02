// The open app windows, as the compositor lists them through the
// wlr-foreign-toplevel-management protocol: one row per window, with its app
// ID, title and state, and requests to bring one forward, minimise or close
// it. labwc sends every window when the shell connects, so a restarted shell
// sees the windows that were already open.
//
// Each window has an ID that stays while it is open, and recent() lists the
// windows in the order they were last active, for the app switcher. The
// protocol says which window is active now, not which was before: the order
// is what the shell has seen since it started, and windows it has never seen
// active come after the others, newest first.
#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <QtWaylandClient/QWaylandClientExtension>

#include "fillscreen.h"
#include "frontwindow.h"
#include "leftfull.h"
#include "qwayland-wlr-foreign-toplevel-management-unstable-v1.h"
#include "recency.h"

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
        // The terminal's app, for a terminal opened to run one.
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
    // Whether the last change put it in full screen (maximised) or made it a
    // window again.
    bool fullChanged() const { return m_fullChanged; }
    // Stays the same while the window is open; never 0.
    int id() const { return m_id; }
    // When the shell last saw it active: larger is more recent, 0 is never.
    quint64 recent() const { return m_recent; }
    void setRecent(quint64 recent) { m_recent = recent; }
    // The screens it shows on, by name.
    QStringList screens() const;
    // A dialog, or another window that belongs to one.
    bool hasParent() const { return m_hasParent; }
    FillScreen &fillScreen() { return m_fillScreen; }

Q_SIGNALS:
    void changed();
    // It came to a screen, or left one.
    void moved();
    void closed();

protected:
    void zwlr_foreign_toplevel_handle_v1_title(const QString &title) override;
    void zwlr_foreign_toplevel_handle_v1_app_id(const QString &appId) override;
    void zwlr_foreign_toplevel_handle_v1_state(wl_array *state) override;
    void zwlr_foreign_toplevel_handle_v1_output_enter(struct ::wl_output *output) override;
    void zwlr_foreign_toplevel_handle_v1_output_leave(struct ::wl_output *output) override;
    void zwlr_foreign_toplevel_handle_v1_parent(struct ::zwlr_foreign_toplevel_handle_v1 *parent) override;
    void zwlr_foreign_toplevel_handle_v1_done() override;
    void zwlr_foreign_toplevel_handle_v1_closed() override;

private:
    State m_state;
    State m_pending;
    QString m_inTerminal;
    // The compositor's screens it is on. Only compared with the ones Qt has:
    // one may be gone.
    QList<struct ::wl_output *> m_outputs;
    bool m_ready = false;
    bool m_fullChanged = false;
    bool m_hasParent = false;
    FillScreen m_fillScreen;
    int m_id;
    quint64 m_recent = 0;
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
    // What shows of the windows: none (all closed or minimised), windows,
    // or a maximised or full-screen one, on any screen (showingOn for one).
    Q_PROPERTY(Showing showing READ showing NOTIFY showingChanged)
    // The app of the window that has the focus, unless it is minimised: the
    // status bar names it. Empty when none has.
    Q_PROPERTY(QString activeAppId READ activeAppId NOTIFY activeAppIdChanged)
    // Goes up whenever a window opens, closes or changes: what asks front()
    // in QML reads it, to be asked again.
    Q_PROPERTY(int revision READ revision NOTIFY windowsChanged)

public:
    enum Role {
        AppIdRole = Qt::UserRole + 1,
        TitleRole,
        ActivatedRole,
        MinimizedRole,
        MaximizedRole,
        FullscreenRole,
        IdRole,
    };
    Q_ENUM(Role)

    // In the order of ShowsOnScreen (frontwindow.h).
    enum Showing {
        NoWindow,
        Windowed,
        Maximised,
    };
    Q_ENUM(Showing)

    static Windows *instance();
    static Windows *create(QQmlEngine *, QJSEngine *);

    bool available() const;
    Showing showing() const { return m_showing; }
    QString activeAppId() const { return m_activeAppId; }
    int revision() const { return m_revision; }
    // A row's ID, and when it was last in use (ToplevelHandle::recent).
    int idOf(int row) const { return m_windows.at(row)->id(); }
    quint64 recentOf(int row) const { return m_windows.at(row)->recent(); }
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const ToplevelHandle::State &state(int row) const { return m_windows.at(row)->state(); }

    // Brings the window forward (and out of minimised) and gives it focus.
    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE void minimize(int row);
    // Asks the app to close the window; it may ask first, to save work.
    Q_INVOKABLE void close(int row);
    // The same, for the window with this ID.
    Q_INVOKABLE void activateWindow(int id);
    Q_INVOKABLE void closeWindow(int id);
    Q_INVOKABLE void minimizeWindow(int id);
    // Full screen (maximised), or a window again at the size it had.
    Q_INVOKABLE void setFullScreen(int id, bool full);
    // The window in front on a screen: id, appId, maximized and fullscreen;
    // empty with none.
    Q_INVOKABLE QVariantMap front(const QString &screen) const;
    // What shows of the windows on one screen. The dock there stays under
    // windows, and waits at the edge under a maximised one.
    Q_INVOKABLE Windows::Showing showingOn(const QString &screen) const;
    // Whether a screen is a built-in one, by its name.
    Q_INVOKABLE static bool isBuiltIn(const QString &screen);
    // Brings the app's window forward, the one used last if it has several;
    // false if it has none. The app is named by its desktop file ID.
    bool activateApp(const QString &desktopId);
    // The windows, most recently active first (recentOrder): for each its
    // id, appId, title, activated and minimized.
    Q_INVOKABLE QVariantList recent() const;

Q_SIGNALS:
    void availableChanged();
    void countChanged();
    // A window opened, closed or changed.
    void windowsChanged();
    void showingChanged();
    void activeAppIdChanged();

private:
    explicit Windows(QObject *parent = nullptr);
    void add(ToplevelHandle *handle);
    void remove(ToplevelHandle *handle);
    void noteActive(ToplevelHandle *handle);
    void noteFull(ToplevelHandle *handle);
    void opened(ToplevelHandle *handle);
    void fillScreens();
    void tellChanged();
    void updateShowing();
    qsizetype rowOf(int id) const;
    QList<OnScreen> onScreens() const;
    void log() const;

    ToplevelManager *m_manager;
    // Windows that have had their first done event, oldest first.
    QList<ToplevelHandle *> m_windows;
    // Goes up each time the shell sees a window become active.
    quint64 m_clock = 0;
    Showing m_showing = NoWindow;
    QString m_activeAppId;
    int m_revision = 0;
    LeftFull m_leftFull;
    // Runs while windows move between screens.
    QTimer m_moving;
};
