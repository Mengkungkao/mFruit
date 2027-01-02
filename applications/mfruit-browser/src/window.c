#include "window.h"

#include <gio/gdesktopappinfo.h>

#include "address.h"
#include "glyph.h"
#include "start.h"
#include "tab.h"

// Below this width it is a phone's, and below this height slim.
#define PHONE "max-width: 599px"
#define SLIM "min-width: 600px and max-height: 519px"
// As many rows a list at the side starts with; the rest comes with scrolling.
#define MORE_ROWS 30

typedef enum { WIDE, SLIM_FORM, PHONE_FORM } Form;

// What the sidebar can show.
enum { TABS, BOOKMARKS, HISTORY, DOWNLOADS, PLACES };
static const struct {
    const char *name, *title, *empty;
} places[PLACES] = {
    {"tabs", "Tabs", ""},
    {"bookmarks", "Bookmarks", "Add a page here with Share, Add Bookmark."},
    {"history", "History", "The pages that you open are kept here."},
    {"downloads", "Downloads", "Nothing was downloaded yet."},
};

// The address and what belongs to it: one in the bar at the top, one at the
// bottom.
typedef struct {
    GtkWidget *box;
    GtkEntry *entry;
    Glyph *state; // a lock, or that it is a search
    GtkWidget *unsafe;
    Glyph *again;
    GtkListBox *guesses; // pages that fit what is being typed
    GtkWidget *tools;    // what makes room for them, or NULL
} Address;

struct _BrowserWindow {
    AdwApplicationWindow parent;
    Library *library;
    WebKitNetworkSession *session;
    Form form;

    AdwTabOverview *overview;
    AdwOverlaySplitView *split;
    AdwTabView *tabs;
    AdwToastOverlay *toasts;

    GtkWidget *top;      // the bar at the top, with the row of tabs under it
    GtkWidget *wide_only[4];
    GtkWidget *slim_only[2];
    GtkWidget *lights;   // the window's round buttons in that bar
    AdwTabBar *tab_bar;
    GtkWidget *bottom;   // the bar at the bottom
    GtkWidget *pill;     // what is left of it while the page is scrolled down
    GtkLabel *pill_site;
    Address addresses[2];

    GtkWidget *side_lights; // the round buttons, while the sidebar is open
    GtkBox *places;         // what the sidebar can show
    GtkLabel *place_names[PLACES];
    GtkToggleButton *place_buttons[PLACES];
    GtkStack *side;
    GtkListBox *lists[PLACES];
    guint rows[PLACES]; // as many are wanted in each
    gboolean scrolled;
    gboolean opening_again;
    gboolean writing_address; // the program and not the person
};

G_DEFINE_FINAL_TYPE(BrowserWindow, browser_window, ADW_TYPE_APPLICATION_WINDOW)

static BrowserTab *current(BrowserWindow *self)
{
    AdwTabPage *page = self->tabs != NULL ? adw_tab_view_get_selected_page(self->tabs) : NULL;
    return page != NULL ? BROWSER_TAB(adw_tab_page_get_child(page)) : NULL;
}

static gboolean is_typing(BrowserWindow *self)
{
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(self));
    return focus != NULL && gtk_widget_get_ancestor(focus, GTK_TYPE_ENTRY) != NULL;
}

// What the bars show ---------------------------------------------------------------

static void enable(BrowserWindow *self, const char *action, gboolean enabled)
{
    g_simple_action_set_enabled(G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(self), action)), enabled);
}

static void update_form(BrowserWindow *self)
{
    if (self->tabs == NULL) // the window is closing
        return;
    const gboolean wide = self->form == WIDE, phone = self->form == PHONE_FORM;
    const char *uri = current(self) != NULL ? browser_tab_uri(current(self)) : "";
    // The start page has nothing to read under the bar.
    const gboolean small = phone && self->scrolled && *uri != '\0' && !is_typing(self);
    gtk_widget_set_visible(self->top, !phone);
    for (gsize i = 0; i < G_N_ELEMENTS(self->wide_only); ++i)
        gtk_widget_set_visible(self->wide_only[i], wide);
    for (gsize i = 0; i < G_N_ELEMENTS(self->slim_only); ++i)
        gtk_widget_set_visible(self->slim_only[i], self->form == SLIM_FORM);
    gtk_widget_set_visible(GTK_WIDGET(self->tab_bar), wide);
    // The round buttons are at the window's top left corner, whatever is there.
    const gboolean side = adw_overlay_split_view_get_show_sidebar(self->split);
    // In full screen they are in the desktop's status bar.
    const gboolean lights = wide && !gtk_window_is_maximized(GTK_WINDOW(self));
    gtk_widget_set_visible(self->lights, lights && !side);
    gtk_widget_set_visible(self->side_lights, lights);
    gtk_orientable_set_orientation(GTK_ORIENTABLE(self->places),
                                   wide ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
    gtk_box_set_homogeneous(self->places, !wide);
    for (int i = 0; i < PLACES; ++i) {
        gtk_widget_set_visible(GTK_WIDGET(self->place_names[i]), wide);
        gtk_widget_set_halign(gtk_widget_get_parent(GTK_WIDGET(self->place_names[i])),
                              wide ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    }
    // The messages at the bottom stay clear of a phone's bar.
    if (phone)
        gtk_widget_add_css_class(GTK_WIDGET(self->toasts), "phone");
    else
        gtk_widget_remove_css_class(GTK_WIDGET(self->toasts), "phone");
    gtk_revealer_set_reveal_child(GTK_REVEALER(self->bottom), phone && !small);
    gtk_revealer_set_reveal_child(GTK_REVEALER(self->pill), small);
    // On a small screen the list covers the page.
    adw_overlay_split_view_set_collapsed(self->split, !wide);
}

static void write_address(BrowserWindow *self, Address *address, const char *text)
{
    // Writing the same again would measure and draw all of it again.
    if (g_str_equal(gtk_editable_get_text(GTK_EDITABLE(address->entry)), text))
        return;
    self->writing_address = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(address->entry), text);
    self->writing_address = FALSE;
}

static void update_progress(BrowserWindow *self)
{
    WebKitWebView *view = browser_tab_view(current(self));
    const double progress = webkit_web_view_is_loading(view) ? MAX(0.08, webkit_web_view_get_estimated_load_progress(view)) : 0;
    for (gsize i = 0; i < G_N_ELEMENTS(self->addresses); ++i)
        gtk_entry_set_progress_fraction(self->addresses[i].entry, progress);
}

static void update_address(BrowserWindow *self, Address *address, const char *uri, gboolean loading)
{
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(self));
    const gboolean typing = focus != NULL && gtk_widget_is_ancestor(focus, GTK_WIDGET(address->entry));
    g_autofree char *shown = address_shown(uri);
    if (!typing)
        write_address(self, address, shown);
    const gboolean unsafe = *uri != '\0' && !address_is_secure(uri) && !address_is_local(uri);
    gtk_widget_set_visible(address->unsafe, unsafe && !typing);
    gtk_widget_set_visible(GTK_WIDGET(address->state), !unsafe && (*uri == '\0' || address_is_secure(uri)) && !typing);
    glyph_set_name(address->state, *uri == '\0' ? "search" : "lock");
    glyph_set_name(address->again, loading ? "stop" : "reload");
    GtkWidget *button = gtk_widget_get_parent(GTK_WIDGET(address->again));
    gtk_widget_set_visible(button, *uri != '\0' && !typing);
    gtk_widget_set_tooltip_text(button, loading ? "Stop" : "Reload");
}

static void update(BrowserWindow *self)
{
    BrowserTab *tab = current(self);
    if (tab == NULL)
        return;
    WebKitWebView *view = browser_tab_view(tab);
    const char *uri = browser_tab_uri(tab);
    const gboolean loading = webkit_web_view_is_loading(view);
    for (gsize i = 0; i < G_N_ELEMENTS(self->addresses); ++i)
        update_address(self, &self->addresses[i], uri, loading);
    update_progress(self);
    enable(self, "back", browser_tab_can_go_back(tab));
    enable(self, "forward", webkit_web_view_can_go_forward(view));
    enable(self, "reload", *uri != '\0');
    enable(self, "copy-link", *uri != '\0');
    enable(self, "other-browser", address_is_web(uri));
    const gboolean kept = library_is_bookmarked(self->library, uri);
    enable(self, "add-bookmark", address_is_web(uri) && !kept);
    enable(self, "remove-bookmark", kept);
    g_autofree char *site = address_shown(uri);
    gtk_label_set_text(self->pill_site, site);
    gtk_window_set_title(GTK_WINDOW(self), browser_tab_title(tab));
    update_form(self);
}

static void fill_tabs(BrowserWindow *self);

static void remember_tabs(BrowserWindow *self)
{
    if (self->opening_again)
        return;
    fill_tabs(self);
    g_autoptr(GPtrArray) uris = g_ptr_array_new();
    const int count = adw_tab_view_get_n_pages(self->tabs);
    int selected = 0;
    for (int i = 0; i < count; ++i) {
        AdwTabPage *page = adw_tab_view_get_nth_page(self->tabs, i);
        const char *uri = browser_tab_uri(BROWSER_TAB(adw_tab_page_get_child(page)));
        if (!address_is_web(uri))
            continue;
        if (adw_tab_page_get_selected(page))
            selected = (int)uris->len;
        g_ptr_array_add(uris, (gpointer)uri);
    }
    g_ptr_array_add(uris, NULL);
    library_set_tabs(self->library, (const char *const *)uris->pdata, selected);
}

// Tabs ------------------------------------------------------------------------------

static void on_tab_changed(BrowserTab *tab, gpointer data)
{
    BrowserWindow *self = data;
    AdwTabPage *page = adw_tab_view_get_page(self->tabs, GTK_WIDGET(tab));
    const char *title = browser_tab_title(tab), *uri = browser_tab_uri(tab);
    const gboolean is_new = g_strcmp0(adw_tab_page_get_title(page), title) != 0
        || g_strcmp0(adw_tab_page_get_keyword(page), uri) != 0;
    adw_tab_page_set_title(page, title);
    adw_tab_page_set_keyword(page, uri); // the search among the cards finds it
    adw_tab_page_set_loading(page, webkit_web_view_is_loading(browser_tab_view(tab)));
    if (tab == current(self))
        update(self);
    if (is_new)
        remember_tabs(self);
}

static void on_tab_progress(BrowserTab *tab, gpointer data)
{
    BrowserWindow *self = data;
    if (tab == current(self))
        update_progress(self);
}

static void on_tab_scrolled(BrowserTab *tab, gboolean down, gpointer data)
{
    BrowserWindow *self = data;
    if (tab != current(self) || self->scrolled == down)
        return;
    self->scrolled = down;
    update_form(self);
}

static BrowserTab *add_tab(BrowserWindow *self, BrowserTab *from, gboolean select);

static BrowserTab *on_tab_opens(BrowserTab *tab, gpointer data)
{
    return add_tab(data, tab, TRUE);
}

static BrowserTab *add_tab(BrowserWindow *self, BrowserTab *from, gboolean select)
{
    BrowserTab *tab = browser_tab_new(self->library, self->session, start_new(self->library), from);
    AdwTabPage *page = adw_tab_view_add_page(self->tabs, GTK_WIDGET(tab),
                                             from != NULL ? adw_tab_view_get_page(self->tabs, GTK_WIDGET(from)) : NULL);
    adw_tab_page_set_title(page, browser_tab_title(tab));
    adw_tab_page_set_live_thumbnail(page, FALSE);
    g_signal_connect_object(tab, "changed", G_CALLBACK(on_tab_changed), self, 0);
    g_signal_connect_object(tab, "progress", G_CALLBACK(on_tab_progress), self, 0);
    g_signal_connect_object(tab, "scrolled", G_CALLBACK(on_tab_scrolled), self, 0);
    g_signal_connect_object(tab, "new-tab", G_CALLBACK(on_tab_opens), self, 0);
    if (select)
        adw_tab_view_set_selected_page(self->tabs, page);
    return tab;
}

static void on_selected(BrowserWindow *self)
{
    BrowserTab *tab = current(self);
    self->scrolled = FALSE;
    if (tab == NULL || self->opening_again)
        return;
    browser_tab_shown(tab);
    update(self);
    remember_tabs(self);
}

// The last tab closes the window, except among the cards, where a new one
// takes its place.
static void on_closed(BrowserWindow *self)
{
    if (adw_tab_view_get_n_pages(self->tabs) > 0) {
        remember_tabs(self);
        return;
    }
    library_set_tabs(self->library, (const char *const[]){NULL}, 0);
    if (adw_tab_overview_get_open(self->overview))
        add_tab(self, NULL, TRUE);
    else
        gtk_window_close(GTK_WINDOW(self));
}

static AdwTabPage *on_new_card(AdwTabOverview *overview, gpointer data)
{
    BrowserWindow *self = data;
    return adw_tab_view_get_page(self->tabs, GTK_WIDGET(add_tab(self, NULL, TRUE)));
}

void browser_window_open(BrowserWindow *self, const char *uri)
{
    BrowserTab *tab = current(self);
    if (tab == NULL || *browser_tab_uri(tab) != '\0')
        tab = add_tab(self, NULL, TRUE);
    if (uri != NULL)
        browser_tab_open(tab, uri);
}

void browser_window_open_again(BrowserWindow *self)
{
    int selected = 0;
    g_auto(GStrv) uris = library_tabs(self->library, &selected);
    self->opening_again = TRUE;
    for (char **uri = uris; *uri != NULL; ++uri) {
        g_autofree char *site = address_shown(*uri);
        browser_tab_open_when_shown(add_tab(self, NULL, FALSE), *uri, site);
    }
    self->opening_again = FALSE;
    const int count = adw_tab_view_get_n_pages(self->tabs);
    if (count == 0)
        add_tab(self, NULL, TRUE);
    else
        adw_tab_view_set_selected_page(self->tabs, adw_tab_view_get_nth_page(self->tabs, CLAMP(selected, 0, count - 1)));
    on_selected(self);
}

// The address -----------------------------------------------------------------------

static Address *address_of(BrowserWindow *self, gpointer entry)
{
    return &self->addresses[GTK_ENTRY(entry) == self->addresses[0].entry ? 0 : 1];
}

static void open_typed(BrowserWindow *self, const char *uri)
{
    BrowserTab *tab = current(self);
    if (uri == NULL || tab == NULL)
        return;
    gtk_widget_grab_focus(GTK_WIDGET(browser_tab_view(tab)));
    browser_tab_open(tab, uri);
}

static void on_typed(GtkEntry *entry, gpointer data)
{
    BrowserWindow *self = data;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(address_of(self, entry)->guesses);
    g_autofree char *uri = row != NULL
        ? g_variant_dup_string(gtk_actionable_get_action_target_value(GTK_ACTIONABLE(row)), NULL)
        : address_from_typed(gtk_editable_get_text(GTK_EDITABLE(entry)));
    open_typed(self, uri);
}

static void show_guesses(Address *address, gboolean shown)
{
    gtk_list_box_unselect_all(address->guesses);
    gtk_widget_set_visible(GTK_WIDGET(address->guesses), shown);
    if (address->tools != NULL)
        gtk_widget_set_visible(address->tools, !shown);
}

// The person changed the address.
static void on_edited(GtkEditable *entry, gpointer data)
{
    BrowserWindow *self = data;
    Address *address = address_of(self, entry);
    if (self->writing_address || !is_typing(self))
        return;
    // As many as fit above the on-screen keyboard.
    const guint most = self->form == WIDE ? 6 : self->form == SLIM_FORM ? 3 : 4;
    g_autoptr(GPtrArray) found = library_suggest(self->library, gtk_editable_get_text(entry), most);
    gtk_list_box_remove_all(address->guesses);
    for (guint i = 0; i < found->len; ++i) {
        GtkWidget *row = start_row_new(g_ptr_array_index(found, i), NULL, TRUE);
        // A press on it must not take the keyboard from the address, which
        // would put the list away under the finger.
        gtk_widget_set_focusable(row, FALSE);
        gtk_list_box_append(address->guesses, row);
    }
    show_guesses(address, found->len > 0);
}

// Down and up go through the pages that fit; Escape leaves the address.
static gboolean on_address_key(GtkEventControllerKey *keys, guint key, guint code, GdkModifierType state, gpointer data)
{
    BrowserWindow *self = data;
    Address *address = address_of(self, gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(keys)));
    if (key == GDK_KEY_Escape && current(self) != NULL) {
        gtk_widget_grab_focus(GTK_WIDGET(browser_tab_view(current(self))));
        return TRUE;
    }
    if ((key != GDK_KEY_Down && key != GDK_KEY_Up) || !gtk_widget_get_visible(GTK_WIDGET(address->guesses)))
        return FALSE;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(address->guesses);
    const int at = (row != NULL ? gtk_list_box_row_get_index(row) : key == GDK_KEY_Down ? -1 : 0) + (key == GDK_KEY_Down ? 1 : -1);
    // Above the first one is what was typed.
    if (at < 0)
        gtk_list_box_unselect_all(address->guesses);
    else if ((row = gtk_list_box_get_row_at_index(address->guesses, at)) != NULL)
        gtk_list_box_select_row(address->guesses, row);
    return TRUE;
}

static gboolean select_all(gpointer data)
{
    gtk_editable_select_region(GTK_EDITABLE(data), 0, -1);
    return G_SOURCE_REMOVE;
}

// The whole address while typing, and only the site's name otherwise.
static void on_entry_focus(GtkEventControllerFocus *focus, GParamSpec *spec, gpointer data)
{
    BrowserWindow *self = data;
    GtkWidget *entry = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(focus));
    const gboolean typing = gtk_event_controller_focus_contains_focus(focus);
    gtk_editable_set_alignment(GTK_EDITABLE(entry), typing ? 0 : 0.5F);
    show_guesses(address_of(self, entry), FALSE);
    update(self);
    if (typing && current(self) != NULL) {
        write_address(self, address_of(self, entry), browser_tab_uri(current(self)));
        // After the press that brought the keyboard here has put its cursor.
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, select_all, g_object_ref(entry), g_object_unref);
    }
}

static void address_init(BrowserWindow *self, Address *address)
{
    address->entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(address->entry, "Search or enter website");
    gtk_entry_set_input_purpose(address->entry, GTK_INPUT_PURPOSE_URL);
    gtk_entry_set_input_hints(address->entry, GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_LOWERCASE);
    gtk_editable_set_alignment(GTK_EDITABLE(address->entry), 0.5F);
    gtk_widget_set_hexpand(GTK_WIDGET(address->entry), TRUE);
    gtk_widget_add_css_class(GTK_WIDGET(address->entry), "address");
    gtk_accessible_update_property(GTK_ACCESSIBLE(address->entry), GTK_ACCESSIBLE_PROPERTY_LABEL, "Address", -1);
    g_signal_connect(address->entry, "activate", G_CALLBACK(on_typed), self);
    g_signal_connect(address->entry, "changed", G_CALLBACK(on_edited), self);
    GtkEventController *keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_address_key), self);
    gtk_widget_add_controller(GTK_WIDGET(address->entry), keys);
    address->guesses = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(address->guesses, GTK_SELECTION_SINGLE);
    gtk_widget_set_can_focus(GTK_WIDGET(address->guesses), FALSE);
    gtk_widget_set_visible(GTK_WIDGET(address->guesses), FALSE);
    gtk_widget_add_css_class(GTK_WIDGET(address->guesses), "guesses");
    GtkEventController *focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "notify::contains-focus", G_CALLBACK(on_entry_focus), self);
    gtk_widget_add_controller(GTK_WIDGET(address->entry), focus);

    GtkWidget *state = glyph_new("lock", 15);
    address->state = MFRUIT_GLYPH(state);
    address->unsafe = gtk_label_new("Not Secure");
    gtk_widget_add_css_class(address->unsafe, "unsafe");
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(left), state);
    gtk_box_append(GTK_BOX(left), address->unsafe);
    gtk_widget_set_halign(left, GTK_ALIGN_START);
    gtk_widget_set_margin_start(left, 14);
    gtk_widget_set_can_target(left, FALSE);
    gtk_widget_add_css_class(left, "quiet");
    GtkWidget *again = glyph_button_new("reload", 18, "Reload", "win.reload-or-stop");
    address->again = MFRUIT_GLYPH(gtk_button_get_child(GTK_BUTTON(again)));
    gtk_widget_set_halign(again, GTK_ALIGN_END);
    gtk_widget_add_css_class(again, "quiet");
    address->box = gtk_overlay_new();
    gtk_widget_set_valign(address->box, GTK_ALIGN_CENTER);
    gtk_overlay_set_child(GTK_OVERLAY(address->box), GTK_WIDGET(address->entry));
    gtk_overlay_add_overlay(GTK_OVERLAY(address->box), left);
    gtk_overlay_add_overlay(GTK_OVERLAY(address->box), again);
}

// The list at the side ---------------------------------------------------------------

static void fill_list(GtkListBox *list, GPtrArray *entries, guint most, const char *glyph)
{
    gtk_list_box_remove_all(list);
    for (guint i = 0; i < MIN(most, entries->len); ++i)
        gtk_list_box_append(list, start_row_new(g_ptr_array_index(entries, i), glyph, TRUE));
}

static void on_tab_row(GtkListBox *list, GtkListBoxRow *row, gpointer data)
{
    BrowserWindow *self = data;
    const int at = gtk_list_box_row_get_index(row);
    if (at < adw_tab_view_get_n_pages(self->tabs))
        adw_tab_view_set_selected_page(self->tabs, adw_tab_view_get_nth_page(self->tabs, at));
    if (self->form != WIDE)
        adw_overlay_split_view_set_show_sidebar(self->split, FALSE);
}

static void fill_tabs(BrowserWindow *self)
{
    const int count = adw_tab_view_get_n_pages(self->tabs);
    g_autofree char *name = g_strdup_printf(count == 1 ? "%d Tab" : "%d Tabs", count);
    gtk_label_set_text(self->place_names[TABS], name);
    if (!adw_overlay_split_view_get_show_sidebar(self->split) || !gtk_toggle_button_get_active(self->place_buttons[TABS]))
        return;
    gtk_list_box_remove_all(self->lists[TABS]);
    for (int i = 0; i < count; ++i) {
        BrowserTab *tab = BROWSER_TAB(adw_tab_page_get_child(adw_tab_view_get_nth_page(self->tabs, i)));
        const LibraryEntry entry = {(char *)browser_tab_uri(tab), (char *)browser_tab_title(tab), 0};
        GtkWidget *row = start_row_new(&entry, NULL, FALSE);
        if (tab == current(self))
            gtk_widget_add_css_class(row, "here");
        gtk_list_box_append(self->lists[TABS], row);
    }
}

// Only the list that is to be seen: a visit changes the history each time.
static void update_lists(BrowserWindow *self)
{
    if (!adw_overlay_split_view_get_show_sidebar(self->split))
        return;
    if (gtk_toggle_button_get_active(self->place_buttons[BOOKMARKS]))
        fill_list(self->lists[BOOKMARKS], library_bookmarks(self->library), self->rows[BOOKMARKS], NULL);
    else if (gtk_toggle_button_get_active(self->place_buttons[HISTORY]))
        fill_list(self->lists[HISTORY], library_history(self->library), self->rows[HISTORY], "history");
}

static void on_end_of_list(GtkScrolledWindow *scroller, GtkPositionType edge, gpointer data)
{
    BrowserWindow *self = data;
    if (edge != GTK_POS_BOTTOM)
        return;
    for (int i = BOOKMARKS; i <= HISTORY; ++i) {
        if (!gtk_toggle_button_get_active(self->place_buttons[i]))
            continue;
        GPtrArray *all = i == HISTORY ? library_history(self->library) : library_bookmarks(self->library);
        const guint end = MIN(self->rows[i] + MORE_ROWS, all->len);
        for (guint at = self->rows[i]; at < end; ++at)
            gtk_list_box_append(self->lists[i], start_row_new(g_ptr_array_index(all, at), i == HISTORY ? "history" : NULL, TRUE));
        self->rows[i] = MAX(self->rows[i], end);
    }
}

static void show_lists(BrowserWindow *self)
{
    self->rows[BOOKMARKS] = self->rows[HISTORY] = MORE_ROWS;
    update_lists(self);
    fill_tabs(self);
}

static void on_side(BrowserWindow *self)
{
    show_lists(self);
    update_form(self);
}

static GtkWidget *empty_new(const char *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_widget_add_css_class(label, "dim-label");
    gtk_widget_set_margin_top(label, 24);
    gtk_widget_set_margin_bottom(label, 24);
    gtk_widget_set_margin_start(label, 12);
    gtk_widget_set_margin_end(label, 12);
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    return label;
}

static void on_place(GtkToggleButton *button, gpointer data)
{
    BrowserWindow *self = data;
    if (!gtk_toggle_button_get_active(button))
        return;
    for (int i = 0; i < PLACES; ++i) {
        if (self->place_buttons[i] == button)
            gtk_stack_set_visible_child_name(self->side, places[i].name);
    }
    if (self->library != NULL)
        show_lists(self);
}

static GtkWidget *window_buttons_new(void);

static GtkWidget *side_new(BrowserWindow *self)
{
    self->side = GTK_STACK(gtk_stack_new());
    self->places = GTK_BOX(gtk_box_new(GTK_ORIENTATION_VERTICAL, 2));
    gtk_widget_add_css_class(GTK_WIDGET(self->places), "places");
    for (int i = 0; i < PLACES; ++i) {
        self->lists[i] = GTK_LIST_BOX(gtk_list_box_new());
        gtk_list_box_set_selection_mode(self->lists[i], GTK_SELECTION_NONE);
        gtk_list_box_set_placeholder(self->lists[i], empty_new(places[i].empty));
        gtk_widget_add_css_class(GTK_WIDGET(self->lists[i]), "place");
        GtkWidget *scroller = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), GTK_WIDGET(self->lists[i]));
        gtk_widget_set_vexpand(scroller, TRUE);
        g_signal_connect(scroller, "edge-reached", G_CALLBACK(on_end_of_list), self);
        gtk_stack_add_named(self->side, scroller, places[i].name);

        GtkWidget *inside = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        GtkWidget *glyph = glyph_new(places[i].name, 20);
        gtk_widget_set_hexpand(glyph, FALSE);
        self->place_names[i] = GTK_LABEL(gtk_label_new(places[i].title));
        gtk_box_append(GTK_BOX(inside), glyph);
        gtk_box_append(GTK_BOX(inside), GTK_WIDGET(self->place_names[i]));
        GtkWidget *button = gtk_toggle_button_new();
        gtk_button_set_child(GTK_BUTTON(button), inside);
        gtk_widget_set_tooltip_text(button, places[i].title);
        gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, places[i].title, -1);
        gtk_widget_add_css_class(button, "flat");
        self->place_buttons[i] = GTK_TOGGLE_BUTTON(button);
        if (i > 0)
            gtk_toggle_button_set_group(self->place_buttons[i], self->place_buttons[0]);
        g_signal_connect(button, "toggled", G_CALLBACK(on_place), self);
        gtk_box_append(self->places, button);
    }
    g_signal_connect(self->lists[TABS], "row-activated", G_CALLBACK(on_tab_row), self);
    gtk_toggle_button_set_active(self->place_buttons[TABS], TRUE);
    self->side_lights = window_buttons_new();
    GtkWidget *handle = gtk_window_handle_new();
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), self->side_lights);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(box, "side");
    gtk_box_append(GTK_BOX(box), handle);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->places));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->side));
    return box;
}

static void show_side(BrowserWindow *self, int place)
{
    const gboolean there = adw_overlay_split_view_get_show_sidebar(self->split);
    const gboolean same = gtk_toggle_button_get_active(self->place_buttons[place]);
    gtk_toggle_button_set_active(self->place_buttons[place], TRUE);
    adw_overlay_split_view_set_show_sidebar(self->split, !there || !same);
}

// Downloads ---------------------------------------------------------------------------

static void on_show_file(AdwToast *toast, gpointer data)
{
    g_autoptr(GFile) file = g_file_new_for_path(g_object_get_data(G_OBJECT(toast), "path"));
    g_autoptr(GtkFileLauncher) launcher = gtk_file_launcher_new(file);
    gtk_file_launcher_open_containing_folder(launcher, data, NULL, NULL, NULL);
}

// A name that is free in Downloads, and no way out of that folder.
static gboolean on_destination(WebKitDownload *download, const char *suggested, gpointer data)
{
    const char *folder = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (folder == NULL)
        folder = g_get_home_dir();
    g_mkdir_with_parents(folder, 0755);
    g_autofree char *name = g_path_get_basename(suggested != NULL && *suggested != '\0' ? suggested : "download");
    if (*name == '.' || *name == G_DIR_SEPARATOR)
        *name = '_';
    const char *ending = strrchr(name, '.');
    const int stem = ending != NULL && ending != name ? (int)(ending - name) : (int)strlen(name);
    g_autofree char *path = g_build_filename(folder, name, NULL);
    for (int i = 2; g_file_test(path, G_FILE_TEST_EXISTS) && i < 1000; ++i) {
        g_autofree char *other = g_strdup_printf("%.*s (%d)%s", stem, name, i, name + stem);
        g_free(path);
        path = g_build_filename(folder, other, NULL);
    }
    webkit_download_set_destination(download, path);
    AdwActionRow *row = g_object_get_data(G_OBJECT(download), "row");
    g_autofree char *shown = g_path_get_basename(path);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), shown);
    return TRUE;
}

static void on_download_progress(WebKitDownload *download, GParamSpec *spec, gpointer data)
{
    g_autofree char *done = g_strdup_printf("%.0f %%", 100 * webkit_download_get_estimated_progress(download));
    adw_action_row_set_subtitle(g_object_get_data(G_OBJECT(download), "row"), done);
}

static void on_download_finished(WebKitDownload *download, gpointer data)
{
    BrowserWindow *self = data;
    if (g_object_get_data(G_OBJECT(download), "failed") != NULL)
        return;
    const char *path = webkit_download_get_destination(download);
    g_autofree char *size = g_format_size(webkit_download_get_received_data_length(download));
    adw_action_row_set_subtitle(g_object_get_data(G_OBJECT(download), "row"), size);
    g_autofree char *name = g_path_get_basename(path);
    g_autofree char *text = g_strdup_printf("%s was downloaded", name);
    AdwToast *toast = adw_toast_new(text);
    adw_toast_set_use_markup(toast, FALSE);
    adw_toast_set_button_label(toast, "Show");
    g_object_set_data_full(G_OBJECT(toast), "path", g_strdup(path), g_free);
    g_signal_connect_object(toast, "button-clicked", G_CALLBACK(on_show_file), self, 0);
    adw_toast_overlay_add_toast(self->toasts, toast);
}

static void on_download_failed(WebKitDownload *download, GError *error, gpointer data)
{
    g_object_set_data(G_OBJECT(download), "failed", GINT_TO_POINTER(1));
    adw_action_row_set_subtitle(g_object_get_data(G_OBJECT(download), "row"), error->message);
}

static void on_download(WebKitNetworkSession *session, WebKitDownload *download, gpointer data)
{
    BrowserWindow *self = data;
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), glyph_new("downloads", 20));
    gtk_list_box_prepend(self->lists[DOWNLOADS], row);
    g_object_set_data_full(G_OBJECT(download), "row", g_object_ref(row), g_object_unref);
    g_signal_connect_object(download, "decide-destination", G_CALLBACK(on_destination), self, 0);
    g_signal_connect_object(download, "notify::estimated-progress", G_CALLBACK(on_download_progress), self, 0);
    g_signal_connect_object(download, "finished", G_CALLBACK(on_download_finished), self, 0);
    g_signal_connect_object(download, "failed", G_CALLBACK(on_download_failed), self, 0);
}

// Actions ------------------------------------------------------------------------------

static void act(GSimpleAction *action, GVariant *value, gpointer data)
{
    BrowserWindow *self = data;
    BrowserTab *tab = current(self);
    const char *name = g_action_get_name(G_ACTION(action));
    if (tab == NULL)
        return;
    WebKitWebView *view = browser_tab_view(tab);
    const char *uri = browser_tab_uri(tab);
    if (g_str_equal(name, "back"))
        browser_tab_back(tab);
    else if (g_str_equal(name, "forward"))
        webkit_web_view_go_forward(view);
    else if (g_str_equal(name, "reload"))
        browser_tab_reload(tab);
    else if (g_str_equal(name, "reload-or-stop") && webkit_web_view_is_loading(view))
        webkit_web_view_stop_loading(view);
    else if (g_str_equal(name, "reload-or-stop"))
        browser_tab_reload(tab);
    else if (g_str_equal(name, "new-tab"))
        add_tab(self, NULL, TRUE);
    else if (g_str_equal(name, "new-tab-to-type")) {
        // From the keyboard. After a touch the on-screen one would come up.
        add_tab(self, NULL, TRUE);
        act(G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(self), "address")), NULL, self);
    }
    else if (g_str_equal(name, "close-tab"))
        adw_tab_view_close_page(self->tabs, adw_tab_view_get_selected_page(self->tabs));
    else if (g_str_equal(name, "tabs"))
        adw_tab_overview_set_open(self->overview, !adw_tab_overview_get_open(self->overview));
    else if (g_str_equal(name, "bookmarks"))
        show_side(self, BOOKMARKS);
    else if (g_str_equal(name, "history"))
        show_side(self, HISTORY);
    else if (g_str_equal(name, "downloads"))
        show_side(self, DOWNLOADS);
    else if (g_str_equal(name, "sidebar"))
        adw_overlay_split_view_set_show_sidebar(self->split, !adw_overlay_split_view_get_show_sidebar(self->split));
    else if (g_str_equal(name, "add-bookmark"))
        library_add_bookmark(self->library, uri, browser_tab_title(tab));
    else if (g_str_equal(name, "remove-bookmark"))
        library_remove_bookmark(self->library, uri);
    else if (g_str_equal(name, "copy-link"))
        gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(self)), uri);
    else if (g_str_equal(name, "show-bar")) {
        self->scrolled = FALSE;
        update_form(self);
    } else if (g_str_equal(name, "address")) {
        self->scrolled = FALSE;
        update_form(self);
        gtk_widget_grab_focus(GTK_WIDGET(self->addresses[self->form == PHONE_FORM ? 1 : 0].entry));
    }
}

// Every address of the start page and the lists comes here.
static void act_open(GSimpleAction *action, GVariant *value, gpointer data)
{
    BrowserWindow *self = data;
    BrowserTab *tab = current(self);
    const char *uri = g_variant_get_string(value, NULL);
    if (tab == NULL || !address_is_web(uri))
        return;
    if (self->form != WIDE)
        adw_overlay_split_view_set_show_sidebar(self->split, FALSE);
    open_typed(self, uri);
}

// For a website that does not work here.
static void act_other_browser(GSimpleAction *action, GVariant *value, gpointer data)
{
    BrowserWindow *self = data;
    g_autoptr(GDesktopAppInfo) chromium = g_desktop_app_info_new("chromium.desktop");
    const char *uri = browser_tab_uri(current(self));
    // Chromium may come to the front.
    g_autoptr(GdkAppLaunchContext) context =
        gdk_display_get_app_launch_context(gtk_widget_get_display(GTK_WIDGET(self)));
    g_autoptr(GError) error = NULL;
    GList link = {(gpointer)uri, NULL, NULL};
    if (!address_is_web(uri))
        return;
    if (chromium == NULL)
        adw_toast_overlay_add_toast(self->toasts, adw_toast_new("Chromium is not installed"));
    else if (!g_app_info_launch_uris(G_APP_INFO(chromium), &link, G_APP_LAUNCH_CONTEXT(context), &error))
        g_warning("Chromium did not start: %s", error->message);
}

static const GActionEntry actions[] = {
    {.name = "back", .activate = act},           {.name = "forward", .activate = act},
    {.name = "reload", .activate = act},         {.name = "reload-or-stop", .activate = act},
    {.name = "new-tab", .activate = act},        {.name = "new-tab-to-type", .activate = act},
    {.name = "close-tab", .activate = act},
    {.name = "tabs", .activate = act},           {.name = "sidebar", .activate = act},
    {.name = "bookmarks", .activate = act},      {.name = "history", .activate = act},
    {.name = "downloads", .activate = act},      {.name = "add-bookmark", .activate = act},
    {.name = "remove-bookmark", .activate = act}, {.name = "copy-link", .activate = act},
    {.name = "show-bar", .activate = act},       {.name = "address", .activate = act},
    {.name = "open", .activate = act_open, .parameter_type = "s"},
    {.name = "other-browser", .activate = act_other_browser},
};

// Putting it together --------------------------------------------------------------------

static GtkWidget *share_new(int size)
{
    g_autoptr(GMenu) menu = g_menu_new();
    static const char *const items[][2] = {
        {"Copy Link", "win.copy-link"},
        {"Add Bookmark", "win.add-bookmark"},
        {"Remove Bookmark", "win.remove-bookmark"},
        {"Open in Chromium", "win.other-browser"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(items); ++i) {
        g_autoptr(GMenuItem) item = g_menu_item_new(items[i][0], items[i][1]);
        g_menu_item_set_attribute(item, "hidden-when", "s", "action-disabled");
        g_menu_append_item(menu, item);
    }
    GtkWidget *button = gtk_menu_button_new();
    gtk_menu_button_set_child(GTK_MENU_BUTTON(button), glyph_new("share", size));
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(menu));
    gtk_widget_set_tooltip_text(button, "Share");
    gtk_widget_add_css_class(button, "glyph");
    gtk_widget_add_css_class(button, "flat");
    return button;
}

// Round and at the left, as on the desktop's other windows.
static GtkWidget *window_buttons_new(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    static const char *const buttons[][3] = {
        {"window.close", "close", "Close"},
        {"window.minimize", "minimize", "Minimise"},
        {"window.toggle-maximized", "maximize", "Full Size"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(buttons); ++i) {
        GtkWidget *button = gtk_button_new();
        gtk_widget_set_focusable(button, FALSE);
        gtk_actionable_set_action_name(GTK_ACTIONABLE(button), buttons[i][0]);
        gtk_widget_add_css_class(button, "light");
        gtk_widget_add_css_class(button, buttons[i][1]);
        gtk_widget_set_tooltip_text(button, buttons[i][2]);
        gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, buttons[i][2], -1);
        gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(box), button);
    }
    gtk_widget_add_css_class(box, "lights");
    return box;
}

static GtkWidget *top_new(BrowserWindow *self)
{
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    int wide = 0, slim = 0;
    gtk_box_append(GTK_BOX(left), self->lights = window_buttons_new());
    gtk_box_append(GTK_BOX(left), self->wide_only[wide++] = glyph_button_new("sidebar", 22, "Sidebar", "win.sidebar"));
    gtk_box_append(GTK_BOX(left), glyph_button_new("back", 22, "Back", "win.back"));
    gtk_box_append(GTK_BOX(left), glyph_button_new("forward", 22, "Forward", "win.forward"));
    gtk_box_append(GTK_BOX(right), self->wide_only[wide++] = glyph_button_new("downloads", 22, "Downloads", "win.downloads"));
    gtk_box_append(GTK_BOX(right), self->wide_only[wide++] = share_new(22));
    gtk_box_append(GTK_BOX(right), self->wide_only[wide++] = glyph_button_new("plus", 22, "New Tab", "win.new-tab"));
    gtk_box_append(GTK_BOX(right), self->slim_only[slim++] = share_new(24));
    gtk_box_append(GTK_BOX(right), self->slim_only[slim++] = glyph_button_new("bookmarks", 24, "Bookmarks", "win.bookmarks"));
    gtk_box_append(GTK_BOX(right), glyph_button_new("tabs", 22, "Tabs", "win.tabs"));

    address_init(self, &self->addresses[0]);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 560);
    adw_clamp_set_child(ADW_CLAMP(clamp), self->addresses[0].box);
    gtk_widget_set_hexpand(clamp, TRUE);
    GtkWidget *row = gtk_center_box_new();
    gtk_center_box_set_start_widget(GTK_CENTER_BOX(row), left);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(row), clamp);
    gtk_center_box_set_end_widget(GTK_CENTER_BOX(row), right);
    gtk_widget_add_css_class(row, "bar");
    GtkWidget *handle = gtk_window_handle_new();
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), row);
    self->tab_bar = adw_tab_bar_new();
    adw_tab_bar_set_view(self->tab_bar, self->tabs);
    gtk_widget_add_css_class(GTK_WIDGET(self->tab_bar), "inline");
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(box, "page-top");
    gtk_box_append(GTK_BOX(box), handle);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->tab_bar));
    return box;
}

static GtkWidget *bottom_new(BrowserWindow *self)
{
    address_init(self, &self->addresses[1]);
    GtkWidget *tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_set_homogeneous(GTK_BOX(tools), TRUE);
    gtk_box_append(GTK_BOX(tools), glyph_button_new("back", 26, "Back", "win.back"));
    gtk_box_append(GTK_BOX(tools), glyph_button_new("forward", 26, "Forward", "win.forward"));
    gtk_box_append(GTK_BOX(tools), share_new(26));
    gtk_box_append(GTK_BOX(tools), glyph_button_new("bookmarks", 26, "Bookmarks", "win.bookmarks"));
    gtk_box_append(GTK_BOX(tools), glyph_button_new("tabs", 26, "Tabs", "win.tabs"));
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(box, "phone-bar");
    self->addresses[1].tools = tools;
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->addresses[1].guesses));
    gtk_box_append(GTK_BOX(box), self->addresses[1].box);
    gtk_box_append(GTK_BOX(box), tools);
    GtkWidget *revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
    gtk_revealer_set_child(GTK_REVEALER(revealer), box);
    gtk_widget_set_valign(revealer, GTK_ALIGN_END);
    return revealer;
}

static GtkWidget *pill_new(BrowserWindow *self)
{
    self->pill_site = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_ellipsize(self->pill_site, PANGO_ELLIPSIZE_END);
    GtkWidget *button = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(button), GTK_WIDGET(self->pill_site));
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.show-bar");
    gtk_widget_set_tooltip_text(button, "Show the Address");
    gtk_widget_add_css_class(button, "site-pill");
    GtkWidget *revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_revealer_set_child(GTK_REVEALER(revealer), button);
    gtk_widget_set_valign(revealer, GTK_ALIGN_END);
    gtk_widget_set_halign(revealer, GTK_ALIGN_CENTER);
    return revealer;
}

static void become_phone(BrowserWindow *self)
{
    self->form = PHONE_FORM;
    adw_overlay_split_view_set_show_sidebar(self->split, FALSE);
    update_form(self);
}

static void become_slim(BrowserWindow *self)
{
    self->form = SLIM_FORM;
    adw_overlay_split_view_set_show_sidebar(self->split, FALSE);
    update_form(self);
}

static void become_wide(BrowserWindow *self)
{
    self->form = WIDE;
    update_form(self);
}

static void add_form(BrowserWindow *self, const char *condition, GCallback become)
{
    AdwBreakpoint *breakpoint = adw_breakpoint_new(adw_breakpoint_condition_parse(condition));
    g_signal_connect_swapped(breakpoint, "apply", become, self);
    g_signal_connect_swapped(breakpoint, "unapply", G_CALLBACK(become_wide), self);
    adw_application_window_add_breakpoint(ADW_APPLICATION_WINDOW(self), breakpoint);
}

static void set_opacity(double value, gpointer data)
{
    gtk_widget_set_opacity(data, value);
}

// The window is there at once, and what is in it fades in.
static void on_map(BrowserWindow *self)
{
    AdwAnimation *animation = adw_timed_animation_new(
        GTK_WIDGET(self->split), 0, 1, 260, adw_callback_animation_target_new(set_opacity, GTK_WIDGET(self->split), NULL));
    adw_animation_play(animation);
}

// On a device's own screen apps are in full screen, as desktop/common/
// builtinscreen.h has it. With a monitor too labwc decides.
static gboolean only_built_in_screens(void)
{
    GListModel *monitors = gdk_display_get_monitors(gdk_display_get_default());
    const guint count = g_list_model_get_n_items(monitors);
    for (guint i = 0; i < count; ++i) {
        g_autoptr(GdkMonitor) monitor = g_list_model_get_item(monitors, i);
        const char *name = gdk_monitor_get_connector(monitor);
        if (name == NULL
            || !(g_str_has_prefix(name, "DSI-") || g_str_has_prefix(name, "eDP-") || g_str_has_prefix(name, "LVDS-")))
            return FALSE;
    }
    return count > 0;
}

static void browser_window_init(BrowserWindow *self)
{
    g_action_map_add_action_entries(G_ACTION_MAP(self), actions, G_N_ELEMENTS(actions), self);
    self->tabs = ADW_TAB_VIEW(adw_tab_view_new());
    self->toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    gtk_widget_set_vexpand(GTK_WIDGET(self->toasts), TRUE);
    self->bottom = bottom_new(self);
    self->pill = pill_new(self);
    GtkWidget *page = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(page), GTK_WIDGET(self->tabs));
    gtk_overlay_add_overlay(GTK_OVERLAY(page), self->pill);
    gtk_overlay_add_overlay(GTK_OVERLAY(page), self->bottom);
    self->top = top_new(self);
    // Under the address at the top, over the page.
    GtkWidget *guesses = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(guesses), 560);
    adw_clamp_set_child(ADW_CLAMP(guesses), GTK_WIDGET(self->addresses[0].guesses));
    gtk_widget_set_valign(guesses, GTK_ALIGN_START);
    gtk_widget_add_css_class(GTK_WIDGET(self->addresses[0].guesses), "card-of-guesses");
    g_object_bind_property(self->addresses[0].guesses, "visible", guesses, "visible", G_BINDING_SYNC_CREATE);
    gtk_overlay_add_overlay(GTK_OVERLAY(page), guesses);
    adw_toast_overlay_set_child(self->toasts, page);
    self->split = ADW_OVERLAY_SPLIT_VIEW(adw_overlay_split_view_new());
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(content), self->top);
    gtk_box_append(GTK_BOX(content), GTK_WIDGET(self->toasts));
    adw_overlay_split_view_set_sidebar(self->split, side_new(self));
    adw_overlay_split_view_set_content(self->split, content);
    adw_overlay_split_view_set_show_sidebar(self->split, FALSE);
    // Only the person opens it, not a larger window.
    adw_overlay_split_view_set_pin_sidebar(self->split, TRUE);
    adw_overlay_split_view_set_max_sidebar_width(self->split, 320);
    adw_overlay_split_view_set_min_sidebar_width(self->split, 260);
    g_signal_connect_swapped(self->split, "notify::show-sidebar", G_CALLBACK(on_side), self);
    self->overview = ADW_TAB_OVERVIEW(adw_tab_overview_new());
    adw_tab_overview_set_view(self->overview, self->tabs);
    adw_tab_overview_set_child(self->overview, GTK_WIDGET(self->split));
    adw_tab_overview_set_enable_new_tab(self->overview, TRUE);
    g_signal_connect(self->overview, "create-tab", G_CALLBACK(on_new_card), self);
    // The window's own buttons would close all of it from among the cards.
    adw_tab_overview_set_show_start_title_buttons(self->overview, FALSE);
    adw_tab_overview_set_show_end_title_buttons(self->overview, FALSE);
    GtkWidget *done = gtk_button_new_with_label("Done");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(done), "win.tabs");
    gtk_widget_add_css_class(done, "flat");
    gtk_widget_add_css_class(done, "done");
    gtk_widget_set_halign(done, GTK_ALIGN_END);
    gtk_widget_set_valign(done, GTK_ALIGN_START);
    g_object_bind_property(self->overview, "open", done, "visible", G_BINDING_SYNC_CREATE);
    GtkWidget *content_and_done = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(content_and_done), GTK_WIDGET(self->overview));
    gtk_overlay_add_overlay(GTK_OVERLAY(content_and_done), done);
    adw_application_window_set_content(ADW_APPLICATION_WINDOW(self), content_and_done);
    g_signal_connect_swapped(self->tabs, "notify::selected-page", G_CALLBACK(on_selected), self);
    g_signal_connect_swapped(self->tabs, "notify::n-pages", G_CALLBACK(on_closed), self);
    g_signal_connect(self, "map", G_CALLBACK(on_map), NULL);
    g_signal_connect(self, "notify::maximized", G_CALLBACK(update_form), NULL);

    // Small enough for the HAT with the on-screen keyboard.
    gtk_widget_set_size_request(GTK_WIDGET(self), 320, 180);
    gtk_window_set_default_size(GTK_WINDOW(self), 1180, 760);
    if (only_built_in_screens())
        gtk_window_maximize(GTK_WINDOW(self));
    add_form(self, PHONE, G_CALLBACK(become_phone));
    add_form(self, SLIM, G_CALLBACK(become_slim));
    update_form(self);
}

static void browser_window_dispose(GObject *object)
{
    BrowserWindow *self = BROWSER_WINDOW(object);
    if (self->tabs != NULL) {
        g_signal_handlers_disconnect_by_data(self->tabs, self);
        g_signal_handlers_disconnect_by_data(self->split, self);
        self->tabs = NULL;
    }
    g_clear_object(&self->library);
    g_clear_object(&self->session);
    G_OBJECT_CLASS(browser_window_parent_class)->dispose(object);
}

static void browser_window_class_init(BrowserWindowClass *class)
{
    G_OBJECT_CLASS(class)->dispose = browser_window_dispose;
}

GtkWidget *browser_window_new(AdwApplication *app, Library *library, WebKitNetworkSession *session)
{
    BrowserWindow *self = g_object_new(BROWSER_TYPE_WINDOW, "application", app, NULL);
    self->library = g_object_ref(library);
    self->session = g_object_ref(session);
    g_signal_connect_object(library, "changed", G_CALLBACK(update_lists), self, G_CONNECT_SWAPPED);
    g_signal_connect_object(library, "changed", G_CALLBACK(update), self, G_CONNECT_SWAPPED);
    g_signal_connect_object(session, "download-started", G_CALLBACK(on_download), self, 0);
    return GTK_WIDGET(self);
}
