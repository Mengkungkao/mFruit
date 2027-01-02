#include "start.h"

#include <adwaita.h>

#include "address.h"
#include "glyph.h"

enum { FAVOURITES = 12, AGAIN = 6, COLOURS = 8 };

typedef struct {
    Library *library;
    GtkFlowBox *favourites;
    GtkListBox *again;
    GtkWidget *again_title;
    gboolean old; // something changed while it was not to be seen
} Start;

static void start_free(gpointer data)
{
    Start *self = data;
    g_object_unref(self->library);
    g_free(self);
}

GtkWidget *start_icon_new(const LibraryEntry *entry, int size)
{
    g_autofree char *site = address_shown(entry->uri);
    const gunichar first = g_unichar_toupper(g_utf8_get_char(*entry->title != '\0' ? entry->title : site));
    char letter[7] = {0};
    g_unichar_to_utf8(first, letter);
    GtkWidget *icon = gtk_label_new(letter);
    // The same colour each time, by the site's name.
    g_autofree char *colour = g_strdup_printf("colour%u", (g_str_hash(site) >> 5) % COLOURS);
    gtk_widget_add_css_class(icon, "site");
    gtk_widget_add_css_class(icon, colour);
    gtk_widget_add_css_class(icon, size < 48 ? "small" : "large");
    gtk_widget_set_size_request(icon, size, size);
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    return icon;
}

GtkWidget *start_row_new(const LibraryEntry *entry, const char *glyph, gboolean opens)
{
    g_autofree char *site = address_shown(entry->uri);
    GtkWidget *row = adw_action_row_new();
    // What a website calls itself is not markup.
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), entry->title);
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), site);
    adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 1);
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 1);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), glyph != NULL ? glyph_new(glyph, 20) : start_icon_new(entry, 30));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    if (opens) {
        gtk_actionable_set_action_name(GTK_ACTIONABLE(row), "win.open");
        gtk_actionable_set_action_target(GTK_ACTIONABLE(row), "s", entry->uri);
    }
    return row;
}

static GtkWidget *favourite_new(const LibraryEntry *entry)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_append(GTK_BOX(box), start_icon_new(entry, 60));
    GtkWidget *name = gtk_label_new(entry->title);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(name), 10);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 10);
    gtk_widget_add_css_class(name, "caption");
    gtk_box_append(GTK_BOX(box), name);
    GtkWidget *button = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(button), box);
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_add_css_class(button, "favourite");
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, entry->title, -1);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.open");
    gtk_actionable_set_action_target(GTK_ACTIONABLE(button), "s", entry->uri);
    return button;
}

static void fill(Start *self)
{
    self->old = FALSE;
    gtk_flow_box_remove_all(self->favourites);
    gtk_list_box_remove_all(self->again);
    GPtrArray *bookmarks = library_bookmarks(self->library);
    for (guint i = 0; i < MIN(FAVOURITES, bookmarks->len); ++i) {
        gtk_flow_box_append(self->favourites, favourite_new(g_ptr_array_index(bookmarks, i)));
        gtk_widget_set_focusable(GTK_WIDGET(gtk_flow_box_get_child_at_index(self->favourites, (int)i)), FALSE);
    }
    GPtrArray *history = library_history(self->library);
    for (guint i = 0; i < MIN(AGAIN, history->len); ++i)
        gtk_list_box_append(self->again, start_row_new(g_ptr_array_index(history, i), "history", TRUE));
    gtk_widget_set_visible(self->again_title, history->len > 0);
    gtk_widget_set_visible(GTK_WIDGET(self->again), history->len > 0);
}

// Only the start page that is shown is worth the work.
static void on_changed(Start *self)
{
    self->old = TRUE;
    if (gtk_widget_get_mapped(GTK_WIDGET(self->favourites)))
        fill(self);
}

static void on_map(Start *self)
{
    if (self->old)
        fill(self);
}

static void on_destroy(Start *self)
{
    g_signal_handlers_disconnect_by_data(self->library, self);
}

static GtkWidget *title_new(const char *text)
{
    GtkWidget *title = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_widget_add_css_class(title, "title-3");
    return title;
}

GtkWidget *start_new(Library *library)
{
    Start *self = g_new0(Start, 1);
    self->library = g_object_ref(library);
    self->favourites = GTK_FLOW_BOX(gtk_flow_box_new());
    gtk_flow_box_set_selection_mode(self->favourites, GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(self->favourites, TRUE);
    gtk_flow_box_set_min_children_per_line(self->favourites, 4);
    gtk_flow_box_set_max_children_per_line(self->favourites, 8);
    gtk_flow_box_set_row_spacing(self->favourites, 8);
    self->again = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(self->again, GTK_SELECTION_NONE);
    gtk_widget_add_css_class(GTK_WIDGET(self->again), "boxed-list");
    self->again_title = title_new("Open Again");

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_add_css_class(box, "start-page");
    gtk_box_append(GTK_BOX(box), title_new("Favourites"));
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->favourites));
    gtk_box_append(GTK_BOX(box), self->again_title);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(self->again));
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 860);
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    GtkWidget *page = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(page), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(page), clamp);
    g_signal_connect_swapped(library, "changed", G_CALLBACK(on_changed), self);
    g_signal_connect_swapped(page, "map", G_CALLBACK(on_map), self);
    g_signal_connect_swapped(page, "destroy", G_CALLBACK(on_destroy), self);
    g_object_set_data_full(G_OBJECT(page), "start", self, start_free);
    fill(self);
    return page;
}
