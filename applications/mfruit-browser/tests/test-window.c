// The browser's window with real pages, which this program serves itself, and
// with a library, a home and a session of the test's own. Needs a compositor;
// exits with 77 (skipped) without one. With PICTURES=<folder> it also keeps a
// picture of each step.
#include <adwaita.h>
#include <glib/gstdio.h>
#include <webkit/webkit.h>

#include "address.h"
#include "graphics.h"
#include "library.h"
#include "look.h"
#include "tab.h"
#include "window.h"

static AdwApplication *app;
static WebKitNetworkSession *session;
static char *folder;
static guint port;

// Serves tests/pages -------------------------------------------------------------

static gboolean serve(GThreadedSocketService *service, GSocketConnection *connection, GObject *source, gpointer data)
{
    g_autoptr(GDataInputStream) in = g_data_input_stream_new(g_io_stream_get_input_stream(G_IO_STREAM(connection)));
    g_data_input_stream_set_newline_type(in, G_DATA_STREAM_NEWLINE_TYPE_CR_LF);
    g_autofree char *request = g_data_input_stream_read_line(in, NULL, NULL, NULL);
    for (char *line; (line = g_data_input_stream_read_line(in, NULL, NULL, NULL)) != NULL && *line != '\0';)
        g_free(line);
    g_auto(GStrv) words = g_strsplit(request != NULL ? request : "", " ", 3);
    if (g_strv_length(words) < 2)
        return TRUE;
    g_autofree char *name = g_path_get_basename(words[1]);
    g_autofree char *path = g_build_filename(TEST_PAGES, name, NULL);
    g_autofree char *content = NULL;
    gsize length = 0;
    const gboolean there = g_file_get_contents(path, &content, &length, NULL);
    g_autofree char *head = g_strdup_printf(
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
        there ? "200 OK" : "404 Not Found", g_str_has_suffix(name, ".html") ? "text/html" : "application/octet-stream",
        length);
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(connection));
    g_output_stream_write_all(out, head, strlen(head), NULL, NULL, NULL);
    if (there)
        g_output_stream_write_all(out, content, length, NULL, NULL, NULL);
    return TRUE;
}

static char *page(const char *name)
{
    return g_strdup_printf("http://127.0.0.1:%u/%s", port, name);
}

// Looking at the window -------------------------------------------------------------

static gboolean wake(gpointer data)
{
    return G_SOURCE_CONTINUE;
}

#define WAIT_FOR(condition)                                                                         \
    do {                                                                                            \
        const gint64 end = g_get_monotonic_time() + 20 * G_USEC_PER_SEC;                            \
        while (!(condition) && g_get_monotonic_time() < end)                                        \
            g_main_context_iteration(NULL, TRUE);                                                   \
        if (!(condition))                                                                           \
            g_error("line %d: waited in vain for %s", __LINE__, #condition);                        \
    } while (0)

static void wait_ms(int ms)
{
    const gint64 end = g_get_monotonic_time() + ms * 1000;
    while (g_get_monotonic_time() < end)
        g_main_context_iteration(NULL, TRUE);
}

// The nth widget of the class that is to be seen.
static GtkWidget *find(GtkWidget *from, const char *class, int *skip)
{
    if (!gtk_widget_get_mapped(from) || !gtk_widget_get_child_visible(from))
        return NULL;
    if (gtk_widget_has_css_class(from, class) && (*skip)-- == 0)
        return from;
    for (GtkWidget *child = gtk_widget_get_first_child(from); child != NULL; child = gtk_widget_get_next_sibling(child)) {
        GtkWidget *found = find(child, class, skip);
        if (found != NULL)
            return found;
    }
    return NULL;
}

static GtkWidget *seen(BrowserWindow *window, const char *class)
{
    int skip = 0;
    return find(GTK_WIDGET(window), class, &skip);
}

static AdwTabView *tabs_in(GtkWidget *from)
{
    if (ADW_IS_TAB_VIEW(from))
        return ADW_TAB_VIEW(from);
    for (GtkWidget *child = gtk_widget_get_first_child(from); child != NULL; child = gtk_widget_get_next_sibling(child)) {
        AdwTabView *found = tabs_in(child);
        if (found != NULL)
            return found;
    }
    return NULL;
}

// Not by what is mapped: libadwaita keeps a closed sidebar mapped, undrawn.
static gboolean has_side(BrowserWindow *window)
{
    GtkWidget *widget = GTK_WIDGET(tabs_in(GTK_WIDGET(window)));
    return adw_overlay_split_view_get_show_sidebar(
        ADW_OVERLAY_SPLIT_VIEW(gtk_widget_get_ancestor(widget, ADW_TYPE_OVERLAY_SPLIT_VIEW)));
}

static int count(BrowserWindow *window)
{
    return adw_tab_view_get_n_pages(tabs_in(GTK_WIDGET(window)));
}

static BrowserTab *tab(BrowserWindow *window)
{
    return BROWSER_TAB(adw_tab_page_get_child(adw_tab_view_get_selected_page(tabs_in(GTK_WIDGET(window)))));
}

static const char *title(BrowserWindow *window)
{
    return gtk_window_get_title(GTK_WINDOW(window));
}

static void act(BrowserWindow *window, const char *action)
{
    gtk_widget_activate_action(GTK_WIDGET(window), action, NULL);
}

// libadwaita complains when the cards close before they are open.
static void open_or_close_cards(BrowserWindow *window)
{
    act(window, "win.tabs");
    wait_ms(1000);
}

static void run(BrowserWindow *window, const char *script)
{
    webkit_web_view_evaluate_javascript(browser_tab_view(tab(window)), script, -1, NULL, NULL, NULL, NULL, NULL);
}

static void type(BrowserWindow *window, const char *text)
{
    GtkWidget *entry = seen(window, "address");
    g_assert_nonnull(entry);
    gtk_editable_set_text(GTK_EDITABLE(entry), text);
    g_signal_emit_by_name(entry, "activate");
}

static void picture(BrowserWindow *window, const char *name)
{
    const char *to = g_getenv("PICTURES");
    if (to == NULL)
        return;
    wait_ms(1500);
    const int width = gtk_widget_get_width(GTK_WIDGET(window)), height = gtk_widget_get_height(GTK_WIDGET(window));
    g_autoptr(GdkPaintable) paintable = gtk_widget_paintable_new(GTK_WIDGET(window));
    GskRenderNode *node = NULL;
    // There is nothing to copy until the next frame.
    for (int i = 0; node == NULL && i < 50; ++i) {
        gtk_widget_queue_draw(GTK_WIDGET(window));
        wait_ms(50);
        GtkSnapshot *snapshot = gtk_snapshot_new();
        gdk_paintable_snapshot(paintable, snapshot, width, height);
        node = gtk_snapshot_free_to_node(snapshot);
    }
    g_assert_nonnull(node);
    g_autoptr(GdkTexture) texture = gsk_renderer_render_texture(
        gtk_native_get_renderer(GTK_NATIVE(window)), node, &GRAPHENE_RECT_INIT(0, 0, (float)width, (float)height));
    gsk_render_node_unref(node);
    g_autofree char *file = g_strdup_printf("%s/%s.png", to, name);
    g_assert_true(gdk_texture_save_to_png(texture, file));
}

// WebKit asks for the keyboard, which a compositor without a screen does not
// have. Every other complaint fails the test.
static gboolean is_serious(const char *domain, GLogLevelFlags level, const char *message, gpointer data)
{
    return strstr(message, "GDK_IS_SEAT (seat)") == NULL;
}

static void say_if_serious(const char *domain, GLogLevelFlags level, const char *message, gpointer data)
{
    if (is_serious(domain, level, message, NULL))
        g_log_default_handler(domain, level, message, NULL);
}

static BrowserWindow *window_new(Library *library, int width, int height)
{
    g_test_log_set_fatal_handler(is_serious, NULL); // for this test only
    GtkWidget *window = browser_window_new(app, library, session);
    gtk_window_set_default_size(GTK_WINDOW(window), width, height);
    browser_window_open_again(BROWSER_WINDOW(window));
    gtk_window_present(GTK_WINDOW(window));
    WAIT_FOR(gtk_widget_get_width(window) == width && gtk_widget_get_height(window) == height);
    wait_ms(400);
    return BROWSER_WINDOW(window);
}

static Library *library_in(const char *name)
{
    g_autofree char *own = g_build_filename(folder, name, NULL);
    return library_new(own);
}

static gboolean is_typing(BrowserWindow *window)
{
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(window));
    return focus != NULL && gtk_widget_get_ancestor(focus, GTK_TYPE_ENTRY) != NULL;
}

// The tests ------------------------------------------------------------------------

static void phone(void)
{
    g_autoptr(Library) library = library_in("phone");
    g_autofree char *hills = page("hills.html");
    BrowserWindow *window = window_new(library, 480, 608);
    g_assert_cmpstr(title(window), ==, "Start Page");
    // The on-screen keyboard comes up only once the person wants to type.
    g_assert_false(is_typing(window));
    WAIT_FOR(seen(window, "phone-bar") != NULL);
    g_assert_null(seen(window, "bar"));
    g_assert_null(seen(window, "site-pill"));
    picture(window, "phone-start");

    type(window, hills);
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    WAIT_FOR(library_history(library)->len == 1);
    WAIT_FOR(g_str_equal(((LibraryEntry *)g_ptr_array_index(library_history(library), 0))->title, "Hills & Harbours"));
    g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(seen(window, "address"))), ==, "127.0.0.1");
    picture(window, "phone-page");
    // Down: only the site's name is left. Up: the bar is back.
    run(window, "scrollTo(0, 500)");
    WAIT_FOR(seen(window, "site-pill") != NULL && seen(window, "phone-bar") == NULL);
    picture(window, "phone-scrolled");
    run(window, "scrollTo(0, 400)");
    WAIT_FOR(seen(window, "phone-bar") != NULL);
    run(window, "scrollTo(0, 900)");
    WAIT_FOR(seen(window, "phone-bar") == NULL);
    act(window, "win.show-bar");
    WAIT_FOR(seen(window, "phone-bar") != NULL);

    act(window, "win.bookmarks");
    WAIT_FOR(has_side(window));
    picture(window, "phone-bookmarks");
    act(window, "win.bookmarks");
    act(window, "win.new-tab");
    g_assert_cmpint(count(window), ==, 2);
    open_or_close_cards(window);
    picture(window, "phone-tabs");
    open_or_close_cards(window);
    gtk_window_destroy(GTK_WINDOW(window));
}

static void lying(void)
{
    g_autoptr(Library) library = library_in("lying");
    g_autofree char *hills = page("hills.html");
    BrowserWindow *window = window_new(library, 640, 448);
    WAIT_FOR(seen(window, "bar") != NULL);
    g_assert_null(seen(window, "phone-bar"));
    g_assert_null(seen(window, "light"));
    type(window, hills);
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    picture(window, "lying-page");
    // Turned upright: the same page with the other bar.
    gtk_window_set_default_size(GTK_WINDOW(window), 480, 608);
    WAIT_FOR(seen(window, "phone-bar") != NULL && seen(window, "bar") == NULL);
    // On a monitor, the page has all of the window until the person wants the
    // sidebar, which does not cover a small screen later.
    gtk_window_set_default_size(GTK_WINDOW(window), 1180, 704);
    WAIT_FOR(seen(window, "light") != NULL);
    WAIT_FOR(gtk_widget_get_width(GTK_WIDGET(browser_tab_view(tab(window)))) == 1180);
    g_assert_false(has_side(window));
    act(window, "win.sidebar");
    WAIT_FOR(has_side(window));
    gtk_window_set_default_size(GTK_WINDOW(window), 480, 608);
    WAIT_FOR(seen(window, "phone-bar") != NULL && !has_side(window));
    gtk_window_destroy(GTK_WINDOW(window));
}

static void wide(void)
{
    g_autoptr(Library) library = library_in("wide");
    g_autofree char *hills = page("hills.html");
    // Nobody listens at the one, and WebKit refuses the other.
    g_autoptr(GSocketListener) listener = g_socket_listener_new();
    g_autofree char *nowhere =
        g_strdup_printf("http://127.0.0.1:%u/", g_socket_listener_add_any_inet_port(listener, NULL, NULL));
    g_socket_listener_close(listener);
    BrowserWindow *window = window_new(library, 1180, 704);
    WAIT_FOR(seen(window, "light") != NULL);
    picture(window, "wide-start");
    type(window, hills);
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    // A page that opens another gets a tab beside its own.
    run(window, "document.getElementById('bread').click()");
    WAIT_FOR(count(window) == 2);
    WAIT_FOR(g_str_equal(title(window), "Bread for <b>Beginners</b>"));
    picture(window, "wide-two");
    act(window, "win.add-bookmark");
    g_autofree char *bread = page("bread.html");
    g_assert_true(library_is_bookmarked(library, bread));
    act(window, "win.sidebar");
    g_assert_false(is_typing(window));
    picture(window, "wide-side");
    act(window, "win.history");
    g_assert_true(has_side(window));
    picture(window, "wide-history");
    open_or_close_cards(window);
    picture(window, "wide-tabs");
    open_or_close_cards(window);
    act(window, "win.sidebar");

    act(window, "win.close-tab");
    WAIT_FOR(count(window) == 1);
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    type(window, nowhere);
    WAIT_FOR(seen(window, "pill") != NULL); // Try Again
    picture(window, "wide-trouble");
    g_assert_cmpstr(browser_tab_uri(tab(window)), ==, nowhere);
    g_assert_cmpstr(title(window), ==, nowhere);
    // Back is the page that was there before.
    act(window, "win.back");
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours") && seen(window, "pill") == NULL);
    type(window, "http://127.0.0.1:25/");
    WAIT_FOR(seen(window, "pill") != NULL);
    act(window, "win.back");
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours") && seen(window, "pill") == NULL);
    gtk_window_destroy(GTK_WINDOW(window));
}

static void again(void)
{
    g_autoptr(Library) library = library_in("again");
    g_autofree char *hills = page("hills.html");
    g_autofree char *bread = page("bread.html");
    library_set_tabs(library, (const char *const[]){hills, bread, NULL}, 1);
    BrowserWindow *window = window_new(library, 1180, 704);
    g_assert_cmpint(count(window), ==, 2);
    WAIT_FOR(g_str_equal(title(window), "Bread for <b>Beginners</b>"));
    // The other one is loaded when it is shown.
    g_assert_cmpuint(library_history(library)->len, <=, 1);
    AdwTabView *tabs = tabs_in(GTK_WIDGET(window));
    adw_tab_view_set_selected_page(tabs, adw_tab_view_get_nth_page(tabs, 0));
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    gtk_window_destroy(GTK_WINDOW(window));
}

static void download(void)
{
    g_autoptr(Library) library = library_in("download");
    g_autofree char *map = page("map.bin");
    g_autofree char *hills = page("hills.html");
    BrowserWindow *window = window_new(library, 480, 608);
    type(window, hills);
    WAIT_FOR(g_str_equal(title(window), "Hills & Harbours"));
    g_autofree char *first = g_build_filename(g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD), "map.bin", NULL);
    g_autofree char *second = g_build_filename(g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD), "map (2).bin", NULL);
    run(window, "document.getElementById('map').click()");
    WAIT_FOR(g_file_test(first, G_FILE_TEST_EXISTS));
    picture(window, "phone-download");
    run(window, "document.getElementById('map').click()");
    WAIT_FOR(g_file_test(second, G_FILE_TEST_EXISTS));
    // The page stayed.
    g_assert_cmpstr(title(window), ==, "Hills & Harbours");
    gtk_window_destroy(GTK_WINDOW(window));
}

static void dark(void)
{
    g_autoptr(Library) library = library_in("phone");
    adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_DARK);
    BrowserWindow *window = window_new(library, 480, 608);
    act(window, "win.new-tab");
    picture(window, "phone-dark");
    gtk_window_destroy(GTK_WINDOW(window));
    window = window_new(library, 1180, 704);
    act(window, "win.sidebar");
    picture(window, "wide-dark");
    gtk_window_destroy(GTK_WINDOW(window));
    adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_DEFAULT);
}

static void remove_all(const char *path)
{
    g_autoptr(GDir) dir = g_file_test(path, G_FILE_TEST_IS_SYMLINK) ? NULL : g_dir_open(path, 0, NULL);
    for (const char *name; dir != NULL && (name = g_dir_read_name(dir)) != NULL;) {
        g_autofree char *inner = g_build_filename(path, name, NULL);
        remove_all(inner);
    }
    g_remove(path);
}

int main(int argc, char **argv)
{
    folder = g_dir_make_tmp("mfruit-browser-XXXXXX", NULL);
    // Nothing of the person who runs the test is read or written.
    g_autofree char *downloads = g_build_filename(folder, "Downloads", NULL);
    g_autofree char *config = g_build_filename(folder, "config", NULL);
    g_autofree char *dirs = g_build_filename(config, "user-dirs.dirs", NULL);
    g_autofree char *line = g_strdup_printf("XDG_DOWNLOAD_DIR=\"%s\"\n", downloads);
    g_mkdir(config, 0700);
    g_file_set_contents(dirs, line, -1, NULL);
    g_setenv("HOME", folder, TRUE);
    g_setenv("XDG_CONFIG_HOME", config, TRUE);
    g_setenv("GSETTINGS_BACKEND", "memory", TRUE);
    // It opens its own pages only, and a build has no rights for the sandbox.
    g_setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", TRUE);
    graphics_prepare();
    g_test_init(&argc, &argv, NULL);
    if (!gtk_init_check()) {
        g_print("There is no compositor: skipped\n");
        remove_all(folder);
        return 77;
    }
    app = adw_application_new("org.mfruitos.Browser", G_APPLICATION_NON_UNIQUE);
    g_application_register(G_APPLICATION(app), NULL, NULL);
    look_follow();
    session = webkit_network_session_new_ephemeral();
    GSocketService *service = g_threaded_socket_service_new(4);
    port = g_socket_listener_add_any_inet_port(G_SOCKET_LISTENER(service), NULL, NULL);
    g_signal_connect(service, "run", G_CALLBACK(serve), NULL);
    g_timeout_add(20, wake, NULL);
    g_log_set_handler("Gdk", G_LOG_LEVEL_CRITICAL | G_LOG_FLAG_FATAL, say_if_serious, NULL);

    g_test_add_func("/window/phone", phone);
    g_test_add_func("/window/lying", lying);
    g_test_add_func("/window/wide", wide);
    g_test_add_func("/window/again", again);
    g_test_add_func("/window/download", download);
    g_test_add_func("/window/dark", dark);
    const int result = g_test_run();
    g_object_unref(session);
    remove_all(folder);
    return result;
}
