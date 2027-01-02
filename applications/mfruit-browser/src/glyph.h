// A small drawing in the colour of the text around it, in the style of the
// desktop's own (desktop/themes/MFruit/Glyph.qml): lines, 24 by 24.
#pragma once

#include <gtk/gtk.h>

#define GLYPH_TYPE (glyph_get_type())
G_DECLARE_FINAL_TYPE(Glyph, glyph, MFRUIT, GLYPH, GtkWidget)

// name is one of those in glyph.c.
GtkWidget *glyph_new(const char *name, int size);
void glyph_set_name(Glyph *self, const char *name);

// A button with a drawing. tooltip is also what a screen reader says.
GtkWidget *glyph_button_new(const char *name, int size, const char *tooltip, const char *action);
