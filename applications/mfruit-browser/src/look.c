#include "look.h"

#include <adwaita.h>

// As desktop/themes/MFruit/Theme.qml has them; tests/test_browser.py compares.
static const struct {
    const char *name, *light, *light_label, *dark, *dark_label;
} accents[] = {
    {"blue", "#1d68e6", "#ffffff", "#4d93ff", "#00102e"},
    {"teal", "#117a8c", "#ffffff", "#42c3d9", "#00181d"},
    {"green", "#1e7f34", "#ffffff", "#3ccf6a", "#00190a"},
    {"yellow", "#8c6900", "#ffffff", "#ffcf33", "#1c1500"},
    {"orange", "#b94d00", "#ffffff", "#ff9a3c", "#1a0e00"},
    {"red", "#d8261b", "#ffffff", "#ff554a", "#210300"},
    {"pink", "#d61a5a", "#ffffff", "#ff5f92", "#24000d"},
    {"purple", "#9848d5", "#ffffff", "#c07cff", "#170028"},
    {"slate", "#6a6f78", "#ffffff", "#a4a9b3", "#0f1114"},
};

static const char interface[] = "org.gnome.desktop.interface";

static void update(GtkCssProvider *provider)
{
    AdwStyleManager *style = adw_style_manager_get_default();
    GSettings *settings = g_object_get_data(G_OBJECT(provider), "settings");
    g_autofree char *name = settings != NULL ? g_settings_get_string(settings, "accent-color") : NULL;
    gsize at = 4; // orange, mFruit OS's own
    for (gsize i = 0; i < G_N_ELEMENTS(accents); ++i) {
        if (g_strcmp0(accents[i].name, name) == 0)
            at = i;
    }
    const gboolean dark = adw_style_manager_get_dark(style);
    const char *accent = dark ? accents[at].dark : accents[at].light;
    g_autofree char *css = g_strdup_printf(
        "@define-color accent_color %s; @define-color accent_bg_color %s; @define-color accent_fg_color %s;"
        "@define-color mf_page %s; @define-color mf_group %s; @define-color mf_raised %s;",
        accent, accent, dark ? accents[at].dark_label : accents[at].light_label,
        dark ? "#000000" : "#f5f4f2", dark ? "#1c1b19" : "#ffffff", dark ? "#2c2a27" : "#ffffff");
    gtk_css_provider_load_from_string(provider, css);
}

// Without a portal libadwaita does not know Dark Mode: it comes from the same
// settings.
static void update_dark(GtkCssProvider *provider)
{
    AdwStyleManager *style = adw_style_manager_get_default();
    GSettings *settings = g_object_get_data(G_OBJECT(provider), "settings");
    if (!adw_style_manager_get_system_supports_color_schemes(style) && settings != NULL) {
        g_autofree char *scheme = g_settings_get_string(settings, "color-scheme");
        adw_style_manager_set_color_scheme(style, g_str_equal(scheme, "prefer-dark") ? ADW_COLOR_SCHEME_FORCE_DARK
                                                                                      : ADW_COLOR_SCHEME_DEFAULT);
    }
    update(provider);
}

void look_follow(void)
{
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
    g_autoptr(GSettingsSchema) schema =
        g_settings_schema_source_lookup(g_settings_schema_source_get_default(), interface, TRUE);
    if (schema != NULL && g_settings_schema_has_key(schema, "accent-color")) {
        GSettings *settings = g_settings_new(interface);
        g_object_set_data_full(G_OBJECT(provider), "settings", settings, g_object_unref);
        g_signal_connect_swapped(settings, "changed::accent-color", G_CALLBACK(update), provider);
        g_signal_connect_swapped(settings, "changed::color-scheme", G_CALLBACK(update_dark), provider);
    }
    g_signal_connect_swapped(adw_style_manager_get_default(), "notify::dark", G_CALLBACK(update), provider);
    update_dark(provider);
}
