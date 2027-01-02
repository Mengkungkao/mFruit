// mFruit Browser: see README.md.
#include <adwaita.h>
#include <webkit/webkit.h>

#include "address.h"
#include "graphics.h"
#include "library.h"
#include "look.h"
#include "window.h"

typedef struct {
    Library *library;
    WebKitNetworkSession *session;
} Browser;

static void start(GApplication *app, gpointer data)
{
    Browser *browser = data;
    g_autofree char *folder = g_build_filename(g_get_user_data_dir(), "mfruit-browser", NULL);
    g_autofree char *websites = g_build_filename(folder, "websites", NULL);
    g_autofree char *cache = g_build_filename(g_get_user_cache_dir(), "mfruit-browser", NULL);
    browser->library = library_new(folder);
    browser->session = webkit_network_session_new(websites, cache);
    // Passwords for websites are not kept, so nobody is asked for a keyring.
    webkit_network_session_set_persistent_credential_storage_enabled(browser->session, FALSE);
    webkit_network_session_set_itp_enabled(browser->session, TRUE);
    look_follow();
    static const struct {
        const char *action, *keys[3];
    } keys[] = {
        {"win.new-tab-to-type", {"<Ctrl>t"}},         {"win.close-tab", {"<Ctrl>w"}},
        {"win.address", {"<Ctrl>l", "F6"}},   {"win.reload", {"<Ctrl>r", "F5"}},
        {"win.back", {"<Alt>Left"}},          {"win.forward", {"<Alt>Right"}},
        {"win.add-bookmark", {"<Ctrl>d"}},    {"win.history", {"<Ctrl>h"}},
        {"win.downloads", {"<Ctrl>j"}},       {"win.tabs", {"<Ctrl><Shift>o"}},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(keys); ++i)
        gtk_application_set_accels_for_action(GTK_APPLICATION(app), keys[i].action, keys[i].keys);
}

static BrowserWindow *window_of(GApplication *app, Browser *browser, gboolean again)
{
    GtkWindow *window = gtk_application_get_active_window(GTK_APPLICATION(app));
    if (window == NULL) {
        window = GTK_WINDOW(browser_window_new(ADW_APPLICATION(app), browser->library, browser->session));
        if (again)
            browser_window_open_again(BROWSER_WINDOW(window));
    }
    return BROWSER_WINDOW(window);
}

static void activate(GApplication *app, gpointer data)
{
    gtk_window_present(GTK_WINDOW(window_of(app, data, TRUE)));
}

static void open(GApplication *app, GFile **files, int count, const char *hint, gpointer data)
{
    BrowserWindow *window = window_of(app, data, TRUE);
    for (int i = 0; i < count; ++i) {
        g_autofree char *uri = g_file_get_uri(files[i]);
        browser_window_open(window, uri);
    }
    gtk_window_present(GTK_WINDOW(window));
}

static void stop(GApplication *app, gpointer data)
{
    Browser *browser = data;
    library_save(browser->library);
    g_clear_object(&browser->library);
    g_clear_object(&browser->session);
}

int main(int argc, char **argv)
{
    Browser browser = {0};
    // Before GTK looks for a screen.
    if (argc == 2 && g_str_equal(argv[1], "--version")) {
        g_print("mfruit-browser %s\n", MFRUITOS_BROWSER_VERSION);
        return 0;
    }
    graphics_prepare();
    g_autoptr(AdwApplication) app = adw_application_new("org.mfruitos.Browser", G_APPLICATION_HANDLES_OPEN);
    g_set_application_name("mFruit Browser");
    g_signal_connect(app, "startup", G_CALLBACK(start), &browser);
    g_signal_connect(app, "activate", G_CALLBACK(activate), &browser);
    g_signal_connect(app, "open", G_CALLBACK(open), &browser);
    g_signal_connect(app, "shutdown", G_CALLBACK(stop), &browser);
    return g_application_run(G_APPLICATION(app), argc, argv);
}
