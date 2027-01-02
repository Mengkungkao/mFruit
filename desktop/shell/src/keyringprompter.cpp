// libgcr's headers first: GLib uses `signals` as a name, which Qt defines.
#define GCR_API_SUBJECT_TO_CHANGE
#include <gcr/gcr.h>

#include "keyringprompter.h"
#include "logging.h"

#include <QPointer>

using namespace Qt::StringLiterals;

namespace {
constexpr char busName[] = "org.gnome.keyring.SystemPrompter";

QString text(const char *from)
{
    return QString::fromUtf8(from).trimmed();
}

// A label of a GTK button: "_Cancel".
QString label(const char *from)
{
    QString out = text(from);
    if (const qsizetype at = out.indexOf(u'_'); at >= 0)
        out.remove(at, 1);
    return out;
}
} // namespace

// One program's prompt, which libgcr drives: it sets the texts, then asks for
// a password or a confirmation, as often as the program wants, and closes it.
struct MfruitKeyringPrompt {
    GObject parent;
    char *title;
    char *message;
    char *description;
    char *warning;
    char *choiceLabel;
    char *callerWindow;
    char *continueLabel;
    char *cancelLabel;
    gboolean choiceChosen;
    gboolean passwordNew;
    // The last answer, in memory that is not swapped.
    char *secret;
    // What the program waits for, and the signal that it stopped waiting.
    GTask *task;
    gulong cancelled;
    // It has asked, and is not closed.
    bool shown;
    QPointer<KeyringAgent> *agent;
};
struct MfruitKeyringPromptClass {
    GObjectClass parent;
};

static void promptInterface(GcrPromptInterface *iface);

G_DEFINE_TYPE_WITH_CODE(MfruitKeyringPrompt, mfruit_keyring_prompt, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(GCR_TYPE_PROMPT, promptInterface))

#define KEYRING_PROMPT(object) (reinterpret_cast<MfruitKeyringPrompt *>(object))

enum {
    PropTitle = 1,
    PropMessage,
    PropDescription,
    PropWarning,
    PropChoiceLabel,
    PropChoiceChosen,
    PropPasswordNew,
    PropPasswordStrength,
    PropCallerWindow,
    PropContinueLabel,
    PropCancelLabel
};

static char **stringProperty(MfruitKeyringPrompt *self, guint id)
{
    switch (id) {
    case PropTitle:
        return &self->title;
    case PropMessage:
        return &self->message;
    case PropDescription:
        return &self->description;
    case PropWarning:
        return &self->warning;
    case PropChoiceLabel:
        return &self->choiceLabel;
    case PropCallerWindow:
        return &self->callerWindow;
    case PropContinueLabel:
        return &self->continueLabel;
    case PropCancelLabel:
        return &self->cancelLabel;
    default:
        return nullptr;
    }
}

static void mfruit_keyring_prompt_init(MfruitKeyringPrompt *self)
{
    self->agent = new QPointer<KeyringAgent>;
}

static void setProperty(GObject *object, guint id, const GValue *value, GParamSpec *spec)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(object);
    if (char **where = stringProperty(self, id)) {
        g_free(*where);
        *where = g_value_dup_string(value);
    } else if (id == PropChoiceChosen) {
        self->choiceChosen = g_value_get_boolean(value);
    } else if (id == PropPasswordNew) {
        self->passwordNew = g_value_get_boolean(value);
    } else {
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
        return;
    }
    g_object_notify_by_pspec(object, spec);
}

static void getProperty(GObject *object, guint id, GValue *value, GParamSpec *spec)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(object);
    if (char **where = stringProperty(self, id))
        g_value_set_string(value, *where ? *where : "");
    else if (id == PropChoiceChosen)
        g_value_set_boolean(value, self->choiceChosen);
    else if (id == PropPasswordNew)
        g_value_set_boolean(value, self->passwordNew);
    else if (id == PropPasswordStrength)
        g_value_set_int(value, 0);
    else
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
}

static void forgetSecret(MfruitKeyringPrompt *self)
{
    gcr_secure_memory_strfree(self->secret);
    self->secret = nullptr;
}

// The task, which is over: whoever takes it completes it.
static GTask *takeTask(MfruitKeyringPrompt *self)
{
    GTask *task = g_steal_pointer(&self->task);
    if (task && self->cancelled)
        g_signal_handler_disconnect(g_task_get_cancellable(task), self->cancelled);
    self->cancelled = 0;
    return task;
}

static void promptFinalize(GObject *object)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(object);
    // The task keeps the prompt: there is none left here.
    forgetSecret(self);
    for (guint id = PropTitle; id <= PropCancelLabel; ++id) {
        if (char **where = stringProperty(self, id))
            g_free(*where);
    }
    delete self->agent;
    G_OBJECT_CLASS(mfruit_keyring_prompt_parent_class)->finalize(object);
}

static void mfruit_keyring_prompt_class_init(MfruitKeyringPromptClass *klass)
{
    GObjectClass *object = G_OBJECT_CLASS(klass);
    object->set_property = setProperty;
    object->get_property = getProperty;
    object->finalize = promptFinalize;
    g_object_class_override_property(object, PropTitle, "title");
    g_object_class_override_property(object, PropMessage, "message");
    g_object_class_override_property(object, PropDescription, "description");
    g_object_class_override_property(object, PropWarning, "warning");
    g_object_class_override_property(object, PropChoiceLabel, "choice-label");
    g_object_class_override_property(object, PropChoiceChosen, "choice-chosen");
    g_object_class_override_property(object, PropPasswordNew, "password-new");
    g_object_class_override_property(object, PropPasswordStrength, "password-strength");
    g_object_class_override_property(object, PropCallerWindow, "caller-window");
    g_object_class_override_property(object, PropContinueLabel, "continue-label");
    g_object_class_override_property(object, PropCancelLabel, "cancel-label");
}

static KeyringQuestion question(MfruitKeyringPrompt *self, bool password)
{
    KeyringQuestion out;
    out.kind = !password ? KeyringQuestion::Confirmation : self->passwordNew ? KeyringQuestion::NewPassword : KeyringQuestion::Password;
    out.title = text(self->title);
    out.message = text(self->message);
    const QString more = text(self->description);
    // gnome-keyring says what it is in the title, and why under the message.
    if (out.title.isEmpty())
        out.title = std::exchange(out.message, {});
    if (!more.isEmpty())
        out.message = more;
    // The keyring that opens with the login: the program's words name neither
    // the passwords in it nor what is to be typed.
    if (password && !self->passwordNew && self->title
        && g_strcmp0(self->title, g_dgettext("gnome-keyring", "Unlock Login Keyring")) == 0) {
        out.login = true;
        out.title = KeyringAgent::tr("Unlock Saved Passwords");
        out.message = KeyringAgent::tr("An app wants to use the passwords saved on this computer.");
    }
    out.warning = text(self->warning);
    out.choice = label(self->choiceLabel);
    out.choiceChosen = self->choiceChosen;
    out.continueText = label(self->continueLabel);
    out.cancelText = label(self->cancelLabel);
    return out;
}

static void onAnswer(MfruitKeyringPrompt *self, bool password, const KeyringAgent::Answer &answer)
{
    GTask *task = takeTask(self);
    if (!task)
        return;
    if (answer.given) {
        gcr_prompt_set_choice_chosen(GCR_PROMPT(self), answer.choiceChosen);
        if (password)
            self->secret = gcr_secure_memory_strdup(answer.secret.constData());
    } else {
        self->shown = false;
    }
    // A password, or none when it was put away; or what a confirmation says.
    if (password)
        g_task_return_pointer(task, self->secret, nullptr);
    else
        g_task_return_int(task, answer.given ? GCR_PROMPT_REPLY_CONTINUE : GCR_PROMPT_REPLY_CANCEL);
    g_object_unref(task);
}

// The program stopped waiting, or has gone.
static void onCancelled(GCancellable *, gpointer data)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(data);
    // Not takeTask(): a handler cannot be taken off while it runs.
    GTask *task = g_steal_pointer(&self->task);
    self->cancelled = 0;
    if (!task)
        return;
    self->shown = false;
    if (*self->agent)
        (*self->agent)->withdraw();
    g_task_return_error_if_cancelled(task);
    g_object_unref(task);
}

static void ask(GcrPrompt *prompt, bool password, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(prompt);
    GTask *task = g_task_new(prompt, cancellable, callback, data);
    if (self->task || !*self->agent) {
        g_task_return_new_error(task, G_IO_ERROR, self->task ? G_IO_ERROR_PENDING : G_IO_ERROR_CLOSED, "Cannot ask now");
        g_object_unref(task);
        return;
    }
    if (g_task_return_error_if_cancelled(task)) {
        g_object_unref(task);
        return;
    }
    forgetSecret(self);
    self->task = task;
    self->shown = true;
    if (cancellable)
        self->cancelled = g_signal_connect(cancellable, "cancelled", G_CALLBACK(onCancelled), self);
    (*self->agent)->ask(
        question(self, password), [self, password](const KeyringAgent::Answer &answer) { onAnswer(self, password, answer); },
        // While the program checks: libgcr tells it that the prompt is closed.
        [self] { gcr_prompt_close(GCR_PROMPT(self)); });
}

static void passwordAsync(GcrPrompt *prompt, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
    ask(prompt, true, cancellable, callback, data);
}

static const char *passwordFinish(GcrPrompt *, GAsyncResult *result, GError **error)
{
    return static_cast<const char *>(g_task_propagate_pointer(G_TASK(result), error));
}

static void confirmAsync(GcrPrompt *prompt, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
    ask(prompt, false, cancellable, callback, data);
}

static GcrPromptReply confirmFinish(GcrPrompt *, GAsyncResult *result, GError **error)
{
    const gssize reply = g_task_propagate_int(G_TASK(result), error);
    return reply == GCR_PROMPT_REPLY_CONTINUE ? GCR_PROMPT_REPLY_CONTINUE : GCR_PROMPT_REPLY_CANCEL;
}

static void close(GcrPrompt *prompt)
{
    MfruitKeyringPrompt *self = KEYRING_PROMPT(prompt);
    if (!self->shown)
        return;
    self->shown = false;
    if (*self->agent)
        (*self->agent)->finish();
    if (GTask *task = takeTask(self)) {
        g_task_return_new_error(task, G_IO_ERROR, G_IO_ERROR_CANCELLED, "Closed");
        g_object_unref(task);
    }
}

static void promptInterface(GcrPromptInterface *iface)
{
    iface->prompt_password_async = passwordAsync;
    iface->prompt_password_finish = passwordFinish;
    iface->prompt_confirm_async = confirmAsync;
    iface->prompt_confirm_finish = confirmFinish;
    iface->prompt_close = close;
}

static GcrPrompt *onNewPrompt(GcrSystemPrompter *, gpointer data)
{
    auto *prompt = static_cast<MfruitKeyringPrompt *>(g_object_new(mfruit_keyring_prompt_get_type(), nullptr));
    *prompt->agent = static_cast<KeyringPrompter *>(data)->agent();
    return GCR_PROMPT(prompt);
}

KeyringPrompter::KeyringPrompter(KeyringAgent *agent, QObject *parent)
    : QObject(parent)
    , m_agent(agent)
{
}

KeyringPrompter::~KeyringPrompter()
{
    if (m_name)
        g_bus_unown_name(m_name);
    if (m_prompter) {
        g_signal_handlers_disconnect_by_data(m_prompter, this);
        if (m_registered)
            gcr_system_prompter_unregister(m_prompter, FALSE);
        g_object_unref(m_prompter);
    }
}

// GNOME's own prompter, which D-Bus starts when nobody has the name, gives it
// up to this one. Nobody gets it from this one: what asks for the password
// is not to be another program without the person noticing.
void KeyringPrompter::start()
{
    m_prompter = gcr_system_prompter_new(GCR_SYSTEM_PROMPTER_SINGLE, mfruit_keyring_prompt_get_type());
    g_signal_connect(m_prompter, "new-prompt", G_CALLBACK(onNewPrompt), this);
    m_name = g_bus_own_name(
        G_BUS_TYPE_SESSION, busName, G_BUS_NAME_OWNER_FLAGS_REPLACE,
        [](GDBusConnection *bus, const gchar *, gpointer self) { static_cast<KeyringPrompter *>(self)->onConnected(bus); },
        [](GDBusConnection *, const gchar *, gpointer self) {
            qCInfo(lcKeyring) << "keyring: programs ask here";
            Q_EMIT static_cast<KeyringPrompter *>(self)->ready();
        },
        [](GDBusConnection *bus, const gchar *, gpointer) {
            qCInfo(lcKeyring) << "keyring:" << (bus ? "another prompter is asked" : "no session bus");
        },
        this, nullptr);
}

void KeyringPrompter::onConnected(GDBusConnection *bus)
{
    // GLib would end the shell with the session bus.
    g_dbus_connection_set_exit_on_close(bus, FALSE);
    gcr_system_prompter_register(m_prompter, bus);
    m_registered = true;
}

KeyringAgent *KeyringAgent::create(QQmlEngine *, QJSEngine *)
{
    auto *agent = new KeyringAgent(nullptr);
    (new KeyringPrompter(agent, agent))->start();
    return agent;
}
