// The start page: favourites as icons, and pages to open again. Each opens
// with the action win.open and its address.
#pragma once

#include <gtk/gtk.h>

#include "library.h"

GtkWidget *start_new(Library *library);

// A coloured tile with the first letter of a website, as its icon.
GtkWidget *start_icon_new(const LibraryEntry *entry, int size);
// A row with an address and its name, for lists. glyph NULL: with its icon.
// opens: pressing it opens the address; otherwise the list says what it does.
GtkWidget *start_row_new(const LibraryEntry *entry, const char *glyph, gboolean opens);
