// polkit's headers first: GLib uses `signals` as a name, which Qt defines.
#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE
#include <polkitagent/polkitagent.h>

#include "polkitagent.h"
#include "logging.h"

#include <cstring>
#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
constexpr int triesAtMost = 6;

// polkit's helper for one user, through polkit's library.
class HelperCheck : public PasswordCheck
{
public:
    HelperCheck(uint uid, const QByteArray &cookie)
    {
        PolkitIdentity *identity = polkit_unix_user_new(gint(uid));
        m_session = polkit_agent_session_new(identity, cookie.constData());
        g_object_unref(identity);
        g_signal_connect(m_session, "request", G_CALLBACK(onRequest), this);
        g_signal_connect(m_session, "show-error", G_CALLBACK(onError), this);
        g_signal_connect(m_session, "show-info", G_CALLBACK(onInfo), this);
        g_signal_connect(m_session, "completed", G_CALLBACK(onCompleted), this);
    }
    ~HelperCheck() override
    {
        g_signal_handlers_disconnect_by_data(m_session, this);
        // Ends the helper, if it still runs.
        if (m_running)
            polkit_agent_session_cancel(m_session);
        g_object_unref(m_session);
    }

    void start() override
    {
        m_running = true;
        polkit_agent_session_initiate(m_session);
    }
    void answer(const QByteArray &text) override { polkit_agent_session_response(m_session, text.constData()); }

private:
    static void onRequest(PolkitAgentSession *, gchar *question, gboolean visible, gpointer self)
    {
        Q_EMIT static_cast<HelperCheck *>(self)->asked(QString::fromUtf8(question), visible);
    }
    static void onError(PolkitAgentSession *, gchar *text, gpointer self)
    {
        Q_EMIT static_cast<HelperCheck *>(self)->said(QString::fromUtf8(text), true);
    }
    static void onInfo(PolkitAgentSession *, gchar *text, gpointer self)
    {
        Q_EMIT static_cast<HelperCheck *>(self)->said(QString::fromUtf8(text), false);
    }
    static void onCompleted(PolkitAgentSession *, gboolean right, gpointer data)
    {
        auto *self = static_cast<HelperCheck *>(data);
        self->m_running = false;
        Q_EMIT self->finished(right);
    }

    PolkitAgentSession *m_session;
    bool m_running = false;
};

// Someone with an account on this computer.
bool find(uint uid, PasswordRequest::Person *person)
{
    const passwd *entry = getpwuid(uid);
    if (!entry)
        return false;
    person->uid = uid;
    person->name = QString::fromLocal8Bit(entry->pw_name);
    person->realName = QString::fromLocal8Bit(entry->pw_gecos).section(u',', 0, 0).trimmed();
    if (person->realName.isEmpty())
        person->realName = person->name;
    return true;
}
} // namespace

// The listener that polkit's library calls: a GObject, as it wants one.
struct MfruitListener {
    PolkitAgentListener parent;
    PolkitAgent *agent;
};
struct MfruitListenerClass {
    PolkitAgentListenerClass parent;
};
G_DEFINE_TYPE(MfruitListener, mfruit_listener, POLKIT_AGENT_TYPE_LISTENER)

static void initiate(PolkitAgentListener *listener, const gchar *action, const gchar *message, const gchar *,
                     PolkitDetails *, const gchar *cookie, GList *identities, GCancellable *cancellable,
                     GAsyncReadyCallback callback, gpointer data)
{
    GTask *task = g_task_new(listener, nullptr, callback, data);
    PolkitAgent *polkit = reinterpret_cast<MfruitListener *>(listener)->agent;
    PasswordRequest request;
    request.action = QString::fromUtf8(action);
    request.message = QString::fromUtf8(message);
    // polkit has made its groups of administrators into users.
    for (GList *item = identities; item; item = item->next) {
        PasswordRequest::Person person;
        if (POLKIT_IS_UNIX_USER(item->data) && find(uint(polkit_unix_user_get_uid(POLKIT_UNIX_USER(item->data))), &person))
            request.people.append(person);
    }
    if (!polkit || request.people.isEmpty()) {
        g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_FAILED, "there is nobody to ask for a password");
        g_object_unref(task);
        return;
    }

    // polkit may take the question back, until it has an answer.
    struct Question {
        PasswordAgent *agent;
        int id = 0;
        GCancellable *cancellable;
        gulong handler = 0;
    };
    auto *question = new Question{polkit->agent(), 0, cancellable, 0};
    if (cancellable)
        g_object_ref(cancellable);
    const QByteArray number(cookie);
    request.check = [polkit, number](const PasswordRequest::Person &person) { return polkit->check(person.uid, number); };
    request.done = [task, question](bool allowed) {
        if (question->cancellable) {
            if (question->handler)
                g_signal_handler_disconnect(question->cancellable, question->handler);
            g_object_unref(question->cancellable);
        }
        delete question;
        if (allowed)
            g_task_return_boolean(task, TRUE);
        else
            g_task_return_new_error(task, POLKIT_ERROR, POLKIT_ERROR_CANCELLED, "the password prompt was put away");
        g_object_unref(task);
    };
    if (cancellable) {
        // Not g_cancellable_connect(), which must not be undone from within.
        question->handler = g_signal_connect(cancellable, "cancelled",
                                             G_CALLBACK(+[](GCancellable *, gpointer data) {
                                                 const auto *question = static_cast<Question *>(data);
                                                 question->agent->withdraw(question->id);
                                             }),
                                             question);
    }
    question->id = polkit->agent()->begin(request);
}

static gboolean initiate_finish(PolkitAgentListener *, GAsyncResult *result, GError **error)
{
    return g_task_propagate_boolean(G_TASK(result), error);
}

static void mfruit_listener_init(MfruitListener *) { }

static void mfruit_listener_class_init(MfruitListenerClass *klass)
{
    klass->parent.initiate_authentication = initiate;
    klass->parent.initiate_authentication_finish = initiate_finish;
}

PolkitAgent::PolkitAgent(PasswordAgent *agent, MakeCheck makeCheck, QObject *parent)
    : QObject(parent)
    , m_agent(agent)
    , m_makeCheck(makeCheck ? std::move(makeCheck)
                            : [](uint uid, const QByteArray &cookie) -> PasswordCheck * { return new HelperCheck(uid, cookie); })
    , m_cancellable(g_cancellable_new())
{
    auto *listener = static_cast<MfruitListener *>(g_object_new(mfruit_listener_get_type(), nullptr));
    listener->agent = this;
    m_listener = &listener->parent;
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &PolkitAgent::start);
}

PolkitAgent::~PolkitAgent()
{
    g_cancellable_cancel(m_cancellable);
    g_object_unref(m_cancellable);
    if (m_registration)
        polkit_agent_listener_unregister(m_registration);
    reinterpret_cast<MfruitListener *>(m_listener)->agent = nullptr;
    g_object_unref(m_listener);
}

// Each step waits for the one before without blocking the shell: the system
// bus, polkit (which D-Bus may have to start), then the session.
void PolkitAgent::start()
{
    ++m_tries;
    g_bus_get(G_BUS_TYPE_SYSTEM, m_cancellable, [](GObject *, GAsyncResult *result, gpointer data) {
        GError *error = nullptr;
        GDBusConnection *bus = g_bus_get_finish(result, &error);
        if (!bus) {
            // Cancelled: the agent has gone.
            if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                static_cast<PolkitAgent *>(data)->failed(QString::fromUtf8(error->message));
            g_error_free(error);
            return;
        }
        // GLib would end the shell with the system bus.
        g_dbus_connection_set_exit_on_close(bus, FALSE);
        g_object_unref(bus);
        auto *self = static_cast<PolkitAgent *>(data);
        polkit_authority_get_async(self->m_cancellable, [](GObject *, GAsyncResult *result, gpointer data) {
            GError *error = nullptr;
            PolkitAuthority *authority = polkit_authority_get_finish(result, &error);
            if (!authority) {
                if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                    static_cast<PolkitAgent *>(data)->failed(QString::fromUtf8(error->message));
                g_error_free(error);
                return;
            }
            // Registering finds this same object, ready.
            auto *self = static_cast<PolkitAgent *>(data);
            self->registerFor(qgetenv("MFRUIT_SHELL_SESSION"));
            g_object_unref(authority);
        }, self);
    }, this);
}

// The login session is the one logind has this process in, or, as systemd's
// user manager runs the shell, the person's session at the screen. Tests, with
// no logind, name one.
void PolkitAgent::registerFor(const QByteArray &session)
{
    GError *error = nullptr;
    PolkitSubject *subject = session.isEmpty()
        ? polkit_unix_session_new_for_process_sync(getpid(), nullptr, &error)
        : polkit_unix_session_new(session.constData());
    if (subject) {
        m_registration = polkit_agent_listener_register(m_listener, POLKIT_AGENT_REGISTER_FLAGS_NONE, subject, nullptr,
                                                        nullptr, &error);
        const char *id = polkit_unix_session_get_session_id(POLKIT_UNIX_SESSION(subject));
        if (m_registration)
            qCInfo(lcPassword).noquote() << "password: polkit asks here for session" << id;
        g_object_unref(subject);
    }
    if (error) {
        failed(QString::fromUtf8(error->message));
        g_error_free(error);
    }
}

void PolkitAgent::failed(const QString &why)
{
    if (m_tries < triesAtMost) {
        qCDebug(lcPassword).noquote() << "password: not registered with polkit yet:" << why;
        m_again.start(500 << m_tries);
        return;
    }
    qCWarning(lcPassword).noquote() << "password: polkit cannot ask for passwords here:" << why;
}

PasswordAgent *PasswordAgent::create(QQmlEngine *, QJSEngine *)
{
    auto *agent = new PasswordAgent(nullptr);
    (new PolkitAgent(agent, {}, agent))->start();
    return agent;
}
