// The person's bookmarks, the pages they opened and the open tabs, kept in
// files of their own in one folder. "changed" says that something is new.
#pragma once

#include <glib-object.h>

typedef struct {
    char *uri;
    char *title;
    gint64 when; // seconds since 1970; 0 for a bookmark
} LibraryEntry;

#define LIBRARY_TYPE (library_get_type())
G_DECLARE_FINAL_TYPE(Library, library, MFRUIT, LIBRARY, GObject)

Library *library_new(const char *folder);

// Lists of LibraryEntry, which the library keeps: bookmarks in the order they
// were added, history with the newest first and each page once.
GPtrArray *library_bookmarks(Library *self);
GPtrArray *library_history(Library *self);

gboolean library_is_bookmarked(Library *self, const char *uri);
void library_add_bookmark(Library *self, const char *uri, const char *title);
void library_remove_bookmark(Library *self, const char *uri);

void library_visit(Library *self, const char *uri, const char *title);
// The page's title, which comes after the visit.
void library_name(Library *self, const char *uri, const char *title);
void library_forget_history(Library *self);

// The bookmarks and pages that fit what is being typed, the best first. Free
// the array only; its entries are the library's, until it changes.
GPtrArray *library_suggest(Library *self, const char *typed, guint most);

// The open tabs, for the next start.
void library_set_tabs(Library *self, const char *const *uris, int selected);
char **library_tabs(Library *self, int *selected);

// Writes what is waiting to be written, and waits until it is on the disk.
// Without this it is written by itself after a while, beside the rest.
void library_save(Library *self);
