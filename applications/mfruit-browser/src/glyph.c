#include "glyph.h"

static const struct {
    const char *name;
    const char *path;
} glyphs[] = {
    {"back", "M 15 5 L 8 12 L 15 19"},
    {"forward", "M 9 5 L 16 12 L 9 19"},
    {"reload", "M 19 12 A 7 7 0 1 1 16.6 6.7 M 17 3 V 7.2 H 12.8"},
    {"stop", "M 7 7 L 17 17 M 17 7 L 7 17"},
    {"share", "M 8.6 10.8 L 15.4 6.9 M 8.6 13.2 L 15.4 17.1 M 9 12 A 2.8 2.8 0 1 1 3.4 12 A 2.8 2.8 0 1 1 9 12 Z "
              "M 20.6 5.6 A 2.8 2.8 0 1 1 15 5.6 A 2.8 2.8 0 1 1 20.6 5.6 Z "
              "M 20.6 18.4 A 2.8 2.8 0 1 1 15 18.4 A 2.8 2.8 0 1 1 20.6 18.4 Z"},
    {"bookmarks", "M 7 4.5 H 17 V 20 L 12 16 L 7 20 Z"},
    {"tabs", "M 9.5 8 H 18.5 A 1.5 1.5 0 0 1 20 9.5 V 18.5 A 1.5 1.5 0 0 1 18.5 20 H 9.5 A 1.5 1.5 0 0 1 8 18.5 "
             "V 9.5 A 1.5 1.5 0 0 1 9.5 8 Z M 4 15 V 5.5 A 1.5 1.5 0 0 1 5.5 4 H 15"},
    {"plus", "M 12 5 V 19 M 5 12 H 19"},
    {"sidebar", "M 5 5 H 19 A 2 2 0 0 1 21 7 V 17 A 2 2 0 0 1 19 19 H 5 A 2 2 0 0 1 3 17 V 7 A 2 2 0 0 1 5 5 Z "
                "M 9.5 5 V 19"},
    {"downloads", "M 12 4 V 15 M 7.5 11 L 12 15.5 L 16.5 11 M 5 20 H 19"},
    {"history", "M 20 12 A 8 8 0 1 1 4 12 A 8 8 0 1 1 20 12 Z M 12 7.5 V 12 L 15 14"},
    {"lock", "M 7 11 H 17 V 19 H 7 Z M 9 11 V 8 A 3 3 0 0 1 15 8 V 11"},
    {"search", "M 17 10.5 A 6.5 6.5 0 1 1 4 10.5 A 6.5 6.5 0 1 1 17 10.5 Z M 15.3 15.3 L 20 20"},
};

struct _Glyph {
    GtkWidget parent;
    const char *name;
    GskPath *path;
    int size;
};

G_DEFINE_FINAL_TYPE(Glyph, glyph, GTK_TYPE_WIDGET)

static void glyph_measure(GtkWidget *widget, GtkOrientation orientation, int for_size, int *minimum, int *natural,
                          int *minimum_baseline, int *natural_baseline)
{
    *minimum = *natural = MFRUIT_GLYPH(widget)->size;
    *minimum_baseline = *natural_baseline = -1;
}

static void glyph_snapshot(GtkWidget *widget, GtkSnapshot *snapshot)
{
    Glyph *self = MFRUIT_GLYPH(widget);
    if (self->path == NULL)
        return;
    const float scale = (float)self->size / 24;
    GdkRGBA color;
    gtk_widget_get_color(widget, &color);
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT((float)(gtk_widget_get_width(widget) - self->size) / 2,
                                                          (float)(gtk_widget_get_height(widget) - self->size) / 2));
    gtk_snapshot_scale(snapshot, scale, scale);
    // Small ones a little heavier, or they look grey.
    GskStroke *stroke = gsk_stroke_new(self->size < 20 ? 2.2F : 1.8F);
    gsk_stroke_set_line_cap(stroke, GSK_LINE_CAP_ROUND);
    gsk_stroke_set_line_join(stroke, GSK_LINE_JOIN_ROUND);
    gtk_snapshot_append_stroke(snapshot, self->path, stroke, &color);
    gsk_stroke_free(stroke);
    gtk_snapshot_restore(snapshot);
}

static void glyph_finalize(GObject *object)
{
    g_clear_pointer(&MFRUIT_GLYPH(object)->path, gsk_path_unref);
    G_OBJECT_CLASS(glyph_parent_class)->finalize(object);
}

static void glyph_class_init(GlyphClass *class)
{
    G_OBJECT_CLASS(class)->finalize = glyph_finalize;
    GTK_WIDGET_CLASS(class)->measure = glyph_measure;
    GTK_WIDGET_CLASS(class)->snapshot = glyph_snapshot;
    gtk_widget_class_set_css_name(GTK_WIDGET_CLASS(class), "glyph");
    gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(class), GTK_ACCESSIBLE_ROLE_PRESENTATION);
}

static void glyph_init(Glyph *self)
{
    self->size = 24;
}

void glyph_set_name(Glyph *self, const char *name)
{
    if (g_strcmp0(self->name, name) == 0)
        return;
    g_clear_pointer(&self->path, gsk_path_unref);
    for (gsize i = 0; i < G_N_ELEMENTS(glyphs); ++i) {
        if (g_strcmp0(glyphs[i].name, name) != 0)
            continue;
        self->name = glyphs[i].name;
        self->path = gsk_path_parse(glyphs[i].path);
    }
    g_return_if_fail(self->path != NULL);
    gtk_widget_queue_draw(GTK_WIDGET(self));
}

GtkWidget *glyph_new(const char *name, int size)
{
    Glyph *self = g_object_new(GLYPH_TYPE, NULL);
    self->size = size;
    glyph_set_name(self, name);
    return GTK_WIDGET(self);
}

GtkWidget *glyph_button_new(const char *name, int size, const char *tooltip, const char *action)
{
    GtkWidget *button = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(button), glyph_new(name, size));
    gtk_widget_add_css_class(button, "flat");
    gtk_widget_add_css_class(button, "glyph");
    gtk_widget_set_tooltip_text(button, tooltip);
    // The page keeps the keyboard.
    gtk_widget_set_focus_on_click(button, FALSE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, tooltip, -1);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), action);
    return button;
}
