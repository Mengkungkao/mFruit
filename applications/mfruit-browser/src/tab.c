#include "tab.h"

#include "address.h"

struct _BrowserTab {
    AdwBin parent;
    Library *library;
    GtkStack *stack; // "start", "page" or "trouble"
    WebKitWebView *view;
    AdwStatusPage *trouble;
    char *waiting;
    char *waiting_title;
    char *asked;  // the address that is being opened
    char *failed; // the address that did not open
};

G_DEFINE_FINAL_TYPE(BrowserTab, browser_tab, ADW_TYPE_BIN)

enum { CHANGED, PROGRESS, SCROLLED, NEW_TAB, SIGNALS };
static guint signals[SIGNALS];

// Tells when the page is scrolled down or up, in a world of its own, which the
// page's own code cannot see or call.
static const char world[] = "mfruit";
static const char watch_scrolling[] =
    "(() => { let from = scrollY, down = false;"
    "addEventListener('scroll', () => {"
    "  const by = scrollY - from;"
    "  if (scrollY < 40 ? down : Math.abs(by) > 24 && (by > 0) !== down) {"
    "    down = !down; webkit.messageHandlers.scrolled.postMessage(down); }"
    "  if (Math.abs(by) > 24 || (by > 0) === down) from = scrollY;"
    "}, { passive: true }); })();";

static void say_changed(BrowserTab *self)
{
    g_signal_emit(self, signals[CHANGED], 0);
}

static void say_progress(BrowserTab *self)
{
    g_signal_emit(self, signals[PROGRESS], 0);
}

static void show(BrowserTab *self, const char *what)
{
    gtk_stack_set_visible_child_name(self->stack, what);
    say_changed(self);
}

static gboolean is_in_trouble(BrowserTab *self)
{
    return g_strcmp0(gtk_stack_get_visible_child_name(self->stack), "trouble") == 0;
}

static void show_trouble(BrowserTab *self, const char *uri, const char *title, const char *why)
{
    g_free(self->failed);
    self->failed = g_strdup(uri);
    g_autofree char *escaped = g_markup_escape_text(why, -1);
    adw_status_page_set_title(self->trouble, title);
    adw_status_page_set_description(self->trouble, escaped);
    show(self, "trouble");
}

static void on_scrolled(WebKitUserContentManager *manager, JSCValue *value, gpointer data)
{
    g_signal_emit(data, signals[SCROLLED], 0, jsc_value_to_boolean(value));
}

static void on_load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
    BrowserTab *self = data;
    if (event == WEBKIT_LOAD_STARTED)
        g_signal_emit(self, signals[SCROLLED], 0, FALSE);
    if (event == WEBKIT_LOAD_COMMITTED) {
        g_autofree char *asked = g_steal_pointer(&self->asked);
        // WebKit says nothing when it does not want to open an address, such
        // as one with the port of a mail server.
        if (asked != NULL && g_strcmp0(webkit_web_view_get_uri(view), "about:blank") == 0)
            show_trouble(self, asked, "This Page Did Not Open", "No website may use this address's port.");
        else
            show(self, "page");
    }
    if (event == WEBKIT_LOAD_FINISHED && address_is_web(webkit_web_view_get_uri(view))
        && g_strcmp0(gtk_stack_get_visible_child_name(self->stack), "page") == 0)
        library_visit(self->library, webkit_web_view_get_uri(view), webkit_web_view_get_title(view));
    say_changed(self);
}

static void on_title(BrowserTab *self)
{
    library_name(self->library, webkit_web_view_get_uri(self->view), webkit_web_view_get_title(self->view));
    say_changed(self);
}

static gboolean on_load_failed(WebKitWebView *view, WebKitLoadEvent event, const char *uri, GError *error, gpointer data)
{
    // Stopped by the person, or it became a download.
    if (g_error_matches(error, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED)
        || g_error_matches(error, WEBKIT_POLICY_ERROR, WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE))
        return TRUE;
    g_autofree char *site = address_shown(uri);
    g_autofree char *why = g_strdup_printf("%s could not be reached. %s.", site, error->message);
    show_trouble(data, uri, "This Page Did Not Open", why);
    return TRUE;
}

static gboolean on_wrong_certificate(WebKitWebView *view, const char *uri, GTlsCertificate *certificate,
                                     GTlsCertificateFlags errors, gpointer data)
{
    g_autofree char *site = address_shown(uri);
    const char *reason = errors & G_TLS_CERTIFICATE_EXPIRED  ? "Its certificate has expired. Is the date of this computer right?"
        : errors & G_TLS_CERTIFICATE_NOT_ACTIVATED           ? "Its certificate is not valid yet. Is the date of this computer right?"
        : errors & G_TLS_CERTIFICATE_BAD_IDENTITY            ? "Its certificate belongs to another website."
                                                             : "Nobody that this computer trusts vouches for it.";
    g_autofree char *why = g_strdup_printf("Someone may be pretending to be %s to read what you send. %s", site, reason);
    show_trouble(data, uri, "This Connection Is Not Safe", why);
    return TRUE;
}

static void on_crashed(WebKitWebView *view, WebKitWebProcessTerminationReason reason, gpointer data)
{
    show_trouble(data, webkit_web_view_get_uri(view), "This Page Stopped Working",
                 reason == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT ? "It needed more memory than there is."
                                                                    : "Reload it to try again.");
}

static GtkWidget *on_create(WebKitWebView *view, WebKitNavigationAction *action, gpointer data)
{
    // Windows that open without a click or a key are advertising.
    if (!webkit_navigation_action_is_user_gesture(action))
        return NULL;
    BrowserTab *opened = NULL;
    g_signal_emit(data, signals[NEW_TAB], 0, &opened);
    return opened != NULL ? GTK_WIDGET(opened->view) : NULL;
}

static gboolean on_decide(WebKitWebView *view, WebKitPolicyDecision *decision, WebKitPolicyDecisionType type, gpointer data)
{
    if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
        if (webkit_response_policy_decision_is_mime_type_supported(WEBKIT_RESPONSE_POLICY_DECISION(decision)))
            return FALSE;
        webkit_policy_decision_download(decision);
        return TRUE;
    }
    WebKitNavigationAction *action =
        webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(action));
    // A click with Ctrl or the middle button opens a tab.
    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && address_is_web(uri)
        && webkit_navigation_action_get_navigation_type(action) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED
        && (webkit_navigation_action_get_mouse_button(action) == GDK_BUTTON_MIDDLE
            || webkit_navigation_action_get_modifiers(action) & GDK_CONTROL_MASK)) {
        BrowserTab *opened = NULL;
        g_signal_emit(data, signals[NEW_TAB], 0, &opened);
        if (opened != NULL)
            browser_tab_open(opened, uri);
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }
    // A web page does not start other programs, but for writing an email.
    g_autofree char *scheme = g_uri_parse_scheme(uri);
    static const char *const fine[] = {"http", "https", "file", "about", "blob", "data", NULL};
    if (scheme == NULL || g_strv_contains(fine, scheme))
        return FALSE;
    if (g_str_equal(scheme, "mailto") && webkit_navigation_action_is_user_gesture(action)) {
        g_autoptr(GtkUriLauncher) launcher = gtk_uri_launcher_new(uri);
        gtk_uri_launcher_launch(launcher, GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(data))), NULL, NULL, NULL);
    }
    webkit_policy_decision_ignore(decision);
    return TRUE;
}

static void on_answered(AdwAlertDialog *dialog, const char *response, gpointer data)
{
    g_autoptr(WebKitPermissionRequest) request = data;
    if (g_str_equal(response, "allow"))
        webkit_permission_request_allow(request);
    else
        webkit_permission_request_deny(request);
}

// The camera, the microphone, the place and notifications: each time.
static gboolean on_permission(WebKitWebView *view, WebKitPermissionRequest *request, gpointer data)
{
    const char *what = NULL;
    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(request))
        what = "know where you are";
    else if (WEBKIT_IS_NOTIFICATION_PERMISSION_REQUEST(request))
        what = "send you notifications";
    else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(request)) {
        WebKitUserMediaPermissionRequest *media = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(request);
        const gboolean sees = webkit_user_media_permission_is_for_video_device(media);
        const gboolean hears = webkit_user_media_permission_is_for_audio_device(media);
        what = sees && hears ? "use the camera and the microphone" : sees ? "use the camera"
            : hears ? "use the microphone" : "see what is on your screen";
    }
    if (what == NULL || gtk_widget_get_root(GTK_WIDGET(data)) == NULL) {
        webkit_permission_request_deny(request);
        return TRUE;
    }
    g_autofree char *site = address_shown(webkit_web_view_get_uri(view));
    g_autofree char *title = g_strdup_printf("Allow %s?", site);
    g_autofree char *body = g_strdup_printf("This website wants to %s.", what);
    AdwDialog *dialog = adw_alert_dialog_new(title, body);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(dialog), "deny", "Don’t Allow", "allow", "Allow", NULL);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dialog), "deny");
    g_signal_connect(dialog, "response", G_CALLBACK(on_answered), g_object_ref(request));
    adw_dialog_present(dialog, GTK_WIDGET(data));
    return TRUE;
}

static WebKitWebView *make_view(WebKitNetworkSession *session, BrowserTab *from)
{
    if (from != NULL)
        return g_object_new(WEBKIT_TYPE_WEB_VIEW, "related-view", from->view, "user-content-manager",
                            webkit_user_content_manager_new(), NULL);
    g_autoptr(WebKitSettings) settings = webkit_settings_new_with_settings(
        "enable-back-forward-navigation-gestures", TRUE, "javascript-can-open-windows-automatically", FALSE,
        "enable-developer-extras", TRUE, NULL);
    g_autoptr(WebKitUserContentManager) manager = webkit_user_content_manager_new();
    return g_object_new(WEBKIT_TYPE_WEB_VIEW, "network-session", session, "settings", settings,
                        "user-content-manager", manager, NULL);
}

BrowserTab *browser_tab_new(Library *library, WebKitNetworkSession *session, GtkWidget *start, BrowserTab *from)
{
    BrowserTab *self = g_object_new(BROWSER_TYPE_TAB, NULL);
    self->library = g_object_ref(library);
    self->view = make_view(session, from);
    gtk_stack_add_named(self->stack, start, "start");
    gtk_stack_add_named(self->stack, GTK_WIDGET(self->view), "page");
    gtk_stack_set_visible_child_name(self->stack, from != NULL ? "page" : "start");

    WebKitUserContentManager *manager = webkit_web_view_get_user_content_manager(self->view);
    g_signal_connect(manager, "script-message-received::scrolled", G_CALLBACK(on_scrolled), self);
    webkit_user_content_manager_register_script_message_handler(manager, "scrolled", world);
    WebKitUserScript *script = webkit_user_script_new_for_world(
        watch_scrolling, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, world, NULL, NULL);
    webkit_user_content_manager_add_script(manager, script);
    webkit_user_script_unref(script);

    for (const char *const *name = (const char *const[]){"uri", "is-loading", NULL};
         *name != NULL; ++name) {
        g_autofree char *detailed = g_strconcat("notify::", *name, NULL);
        g_signal_connect_swapped(self->view, detailed, G_CALLBACK(say_changed), self);
    }
    g_signal_connect_swapped(self->view, "notify::estimated-load-progress", G_CALLBACK(say_progress), self);
    g_signal_connect_swapped(self->view, "notify::title", G_CALLBACK(on_title), self);
    g_signal_connect(self->view, "load-changed", G_CALLBACK(on_load_changed), self);
    g_signal_connect(self->view, "load-failed", G_CALLBACK(on_load_failed), self);
    g_signal_connect(self->view, "load-failed-with-tls-errors", G_CALLBACK(on_wrong_certificate), self);
    g_signal_connect(self->view, "web-process-terminated", G_CALLBACK(on_crashed), self);
    g_signal_connect(self->view, "create", G_CALLBACK(on_create), self);
    g_signal_connect(self->view, "decide-policy", G_CALLBACK(on_decide), self);
    g_signal_connect(self->view, "permission-request", G_CALLBACK(on_permission), self);
    return self;
}

static void browser_tab_init(BrowserTab *self)
{
    self->stack = GTK_STACK(gtk_stack_new());
    gtk_stack_set_transition_type(self->stack, GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    self->trouble = ADW_STATUS_PAGE(adw_status_page_new());
    GtkWidget *again = gtk_button_new_with_label("Try Again");
    gtk_widget_set_halign(again, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(again, "pill");
    gtk_widget_add_css_class(again, "suggested-action");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(again), "win.reload");
    adw_status_page_set_child(self->trouble, again);
    gtk_stack_add_named(self->stack, GTK_WIDGET(self->trouble), "trouble");
    adw_bin_set_child(ADW_BIN(self), GTK_WIDGET(self->stack));
}

static void browser_tab_dispose(GObject *object)
{
    BrowserTab *self = BROWSER_TAB(object);
    if (self->view != NULL) {
        g_signal_handlers_disconnect_by_data(webkit_web_view_get_user_content_manager(self->view), self);
        g_signal_handlers_disconnect_by_data(self->view, self);
        self->view = NULL;
    }
    g_clear_object(&self->library);
    g_clear_pointer(&self->waiting, g_free);
    g_clear_pointer(&self->waiting_title, g_free);
    g_clear_pointer(&self->asked, g_free);
    g_clear_pointer(&self->failed, g_free);
    G_OBJECT_CLASS(browser_tab_parent_class)->dispose(object);
}

static void browser_tab_class_init(BrowserTabClass *class)
{
    G_OBJECT_CLASS(class)->dispose = browser_tab_dispose;
    signals[CHANGED] = g_signal_new("changed", BROWSER_TYPE_TAB, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    signals[PROGRESS] = g_signal_new("progress", BROWSER_TYPE_TAB, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    signals[SCROLLED] = g_signal_new("scrolled", BROWSER_TYPE_TAB, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE,
                                     1, G_TYPE_BOOLEAN);
    signals[NEW_TAB] = g_signal_new("new-tab", BROWSER_TYPE_TAB, G_SIGNAL_RUN_LAST, 0, g_signal_accumulator_first_wins,
                                    NULL, NULL, BROWSER_TYPE_TAB, 0);
}

void browser_tab_open(BrowserTab *self, const char *uri)
{
    g_clear_pointer(&self->waiting, g_free);
    g_clear_pointer(&self->waiting_title, g_free);
    g_free(self->asked);
    self->asked = g_strdup(uri);
    show(self, "page");
    webkit_web_view_load_uri(self->view, uri);
}

void browser_tab_open_when_shown(BrowserTab *self, const char *uri, const char *title)
{
    g_free(self->waiting);
    g_free(self->waiting_title);
    self->waiting = g_strdup(uri);
    self->waiting_title = g_strdup(title);
    show(self, "page");
}

void browser_tab_shown(BrowserTab *self)
{
    if (self->waiting == NULL)
        return;
    g_autofree char *uri = g_steal_pointer(&self->waiting);
    browser_tab_open(self, uri);
}

void browser_tab_reload(BrowserTab *self)
{
    if (is_in_trouble(self)) {
        g_autofree char *uri = g_steal_pointer(&self->failed);
        if (uri != NULL)
            browser_tab_open(self, uri);
    } else {
        webkit_web_view_reload(self->view);
    }
}

// The page before one that did not open is still there, behind the message.
static gboolean is_page_behind(BrowserTab *self)
{
    WebKitBackForwardListItem *item =
        webkit_back_forward_list_get_current_item(webkit_web_view_get_back_forward_list(self->view));
    const char *uri = item != NULL ? webkit_back_forward_list_item_get_uri(item) : NULL;
    return is_in_trouble(self) && uri != NULL && g_strcmp0(uri, self->failed) != 0 && !g_str_equal(uri, "about:blank");
}

gboolean browser_tab_can_go_back(BrowserTab *self)
{
    return is_page_behind(self) || webkit_web_view_can_go_back(self->view);
}

void browser_tab_back(BrowserTab *self)
{
    if (is_page_behind(self))
        show(self, "page");
    else
        webkit_web_view_go_back(self->view);
}

WebKitWebView *browser_tab_view(BrowserTab *self)
{
    return self->view;
}

const char *browser_tab_uri(BrowserTab *self)
{
    if (self->waiting != NULL)
        return self->waiting;
    if (g_strcmp0(gtk_stack_get_visible_child_name(self->stack), "start") == 0)
        return "";
    if (self->failed != NULL && is_in_trouble(self))
        return self->failed;
    const char *uri = webkit_web_view_get_uri(self->view);
    return uri != NULL ? uri : "";
}

const char *browser_tab_title(BrowserTab *self)
{
    if (self->waiting_title != NULL)
        return self->waiting_title;
    const char *title = is_in_trouble(self) ? NULL : webkit_web_view_get_title(self->view);
    const char *uri = browser_tab_uri(self);
    return *uri == '\0' ? "Start Page" : title != NULL && *title != '\0' ? title : uri;
}
