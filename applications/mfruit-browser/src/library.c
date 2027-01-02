#include "library.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <errno.h>
#include <string.h>

// As many pages are remembered.
enum { MOST_PAGES = 1000, MOST_TITLE = 300, WRITE_AFTER = 5 };

struct _Library {
    GObject parent;
    char *folder;
    GPtrArray *bookmarks;
    GPtrArray *history;
    char **tabs;
    int selected;
    gboolean bookmarks_wait, history_waits, tabs_wait;
    guint waiting; // the timer until the next writing
    // One thread writes, in the order of asking: an SD card can take a second,
    // and the window must not stand still for it.
    GThreadPool *writer;
    GMutex mutex;
    GCond written;
    int to_write;
};

G_DEFINE_FINAL_TYPE(Library, library, G_TYPE_OBJECT)

static guint changed;

static void entry_free(gpointer data)
{
    LibraryEntry *entry = data;
    g_free(entry->uri);
    g_free(entry->title);
    g_free(entry);
}

static LibraryEntry *entry_new(const char *uri, const char *title, gint64 when)
{
    LibraryEntry *entry = g_new0(LibraryEntry, 1);
    g_autofree char *valid = g_utf8_make_valid(title != NULL && *title != '\0' ? title : uri, -1);
    entry->uri = g_strdup(uri);
    entry->title = g_utf8_substring(valid, 0, MIN(MOST_TITLE, g_utf8_strlen(valid, -1)));
    entry->when = when;
    return entry;
}

static int find(GPtrArray *list, const char *uri)
{
    for (guint i = 0; i < list->len; ++i) {
        const LibraryEntry *entry = g_ptr_array_index(list, i);
        if (g_strcmp0(entry->uri, uri) == 0)
            return (int)i;
    }
    return -1;
}

// Files --------------------------------------------------------------------------

typedef struct {
    char *folder, *name, *text;
    gsize length;
} Writing;

// In the writer's thread. The new file is complete on the card before it takes
// the old one's place: the Pi is often switched off without a word.
static void write_one(gpointer data, gpointer user_data)
{
    Writing *writing = data;
    Library *self = user_data;
    g_autofree char *path = g_build_filename(writing->folder, writing->name, NULL);
    g_autoptr(GError) error = NULL;
    if (g_mkdir_with_parents(writing->folder, 0700) != 0
        || !g_file_set_contents_full(path, writing->text, (gssize)writing->length,
                                     G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, &error))
        g_warning("%s could not be written: %s", path, error != NULL ? error->message : g_strerror(errno));
    g_free(writing->folder);
    g_free(writing->name);
    g_free(writing->text);
    g_free(writing);
    g_mutex_lock(&self->mutex);
    --self->to_write;
    g_cond_broadcast(&self->written);
    g_mutex_unlock(&self->mutex);
}

static void write_file(Library *self, const char *name, GKeyFile *file)
{
    Writing *writing = g_new0(Writing, 1);
    writing->folder = g_strdup(self->folder);
    writing->name = g_strdup(name);
    writing->text = g_key_file_to_data(file, &writing->length, NULL);
    g_mutex_lock(&self->mutex);
    ++self->to_write;
    g_mutex_unlock(&self->mutex);
    g_thread_pool_push(self->writer, writing, NULL);
}

static GKeyFile *read_file(Library *self, const char *name)
{
    g_autofree char *path = g_build_filename(self->folder, name, NULL);
    GKeyFile *file = g_key_file_new();
    g_autoptr(GError) error = NULL;
    if (!g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, &error)
        && !g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        g_warning("%s could not be read: %s", path, error->message);
    return file;
}

static void write_list(Library *self, const char *name, GPtrArray *list)
{
    g_autoptr(GKeyFile) file = g_key_file_new();
    for (guint i = 0; i < list->len; ++i) {
        const LibraryEntry *entry = g_ptr_array_index(list, i);
        g_autofree char *group = g_strdup_printf("%u", i + 1);
        g_key_file_set_string(file, group, "uri", entry->uri);
        g_key_file_set_string(file, group, "title", entry->title);
        if (entry->when != 0)
            g_key_file_set_int64(file, group, "when", entry->when);
    }
    // So that an empty list differs from a file that was never there.
    if (list->len == 0)
        g_key_file_set_comment(file, NULL, NULL, " empty", NULL);
    write_file(self, name, file);
}

static void read_list(Library *self, const char *name, GPtrArray *list)
{
    g_autoptr(GKeyFile) file = read_file(self, name);
    g_auto(GStrv) groups = g_key_file_get_groups(file, NULL);
    for (char **group = groups; *group != NULL; ++group) {
        g_autofree char *uri = g_key_file_get_string(file, *group, "uri", NULL);
        g_autofree char *title = g_key_file_get_string(file, *group, "title", NULL);
        if (uri != NULL && *uri != '\0')
            g_ptr_array_add(list, entry_new(uri, title, g_key_file_get_int64(file, *group, "when", NULL)));
    }
}

// Starts to write what is new.
static void write_new(Library *self)
{
    g_clear_handle_id(&self->waiting, g_source_remove);
    if (self->bookmarks_wait)
        write_list(self, "bookmarks.ini", self->bookmarks);
    if (self->history_waits)
        write_list(self, "history.ini", self->history);
    if (self->tabs_wait) {
        g_autoptr(GKeyFile) file = g_key_file_new();
        g_key_file_set_string_list(file, "tabs", "open", (const char *const *)self->tabs, g_strv_length(self->tabs));
        g_key_file_set_integer(file, "tabs", "selected", self->selected);
        write_file(self, "tabs.ini", file);
    }
    self->bookmarks_wait = self->history_waits = self->tabs_wait = FALSE;
}

void library_save(Library *self)
{
    write_new(self);
    g_mutex_lock(&self->mutex);
    while (self->to_write > 0)
        g_cond_wait(&self->written, &self->mutex);
    g_mutex_unlock(&self->mutex);
}

static gboolean save_now(gpointer data)
{
    Library *self = data;
    self->waiting = 0;
    write_new(self);
    return G_SOURCE_REMOVE;
}

// Not at each page: an SD card wears out.
static void save_later(Library *self)
{
    if (self->waiting == 0)
        self->waiting = g_timeout_add_seconds(WRITE_AFTER, save_now, self);
}

// What a new person finds: pages that say something about this computer.
static void first_bookmarks(Library *self)
{
    static const char *const first[][2] = {
        {"https://github.com/Mengkungkao/mFruit", "mFruit OS"},
        {"https://www.raspberrypi.com/documentation/", "Raspberry Pi"},
        {"https://www.debian.org/", "Debian"},
        {"https://www.wikipedia.org/", "Wikipedia"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(first); ++i)
        g_ptr_array_add(self->bookmarks, entry_new(first[i][0], first[i][1], 0));
}

// The object ------------------------------------------------------------------

Library *library_new(const char *folder)
{
    Library *self = g_object_new(LIBRARY_TYPE, NULL);
    self->folder = g_strdup(folder);
    g_autofree char *bookmarks = g_build_filename(folder, "bookmarks.ini", NULL);
    if (g_file_test(bookmarks, G_FILE_TEST_EXISTS))
        read_list(self, "bookmarks.ini", self->bookmarks);
    else
        first_bookmarks(self);
    read_list(self, "history.ini", self->history);
    g_autoptr(GKeyFile) file = read_file(self, "tabs.ini");
    self->tabs = g_key_file_get_string_list(file, "tabs", "open", NULL, NULL);
    self->selected = g_key_file_get_integer(file, "tabs", "selected", NULL);
    if (self->tabs == NULL)
        self->tabs = g_new0(char *, 1);
    return self;
}

static void library_init(Library *self)
{
    self->bookmarks = g_ptr_array_new_with_free_func(entry_free);
    self->history = g_ptr_array_new_with_free_func(entry_free);
    self->writer = g_thread_pool_new(write_one, self, 1, FALSE, NULL);
    g_mutex_init(&self->mutex);
    g_cond_init(&self->written);
}

static void library_finalize(GObject *object)
{
    Library *self = MFRUIT_LIBRARY(object);
    library_save(self);
    g_thread_pool_free(self->writer, FALSE, TRUE);
    g_mutex_clear(&self->mutex);
    g_cond_clear(&self->written);
    g_ptr_array_unref(self->bookmarks);
    g_ptr_array_unref(self->history);
    g_strfreev(self->tabs);
    g_free(self->folder);
    G_OBJECT_CLASS(library_parent_class)->finalize(object);
}

static void library_class_init(LibraryClass *class)
{
    G_OBJECT_CLASS(class)->finalize = library_finalize;
    changed = g_signal_new("changed", LIBRARY_TYPE, G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

GPtrArray *library_bookmarks(Library *self)
{
    return self->bookmarks;
}

GPtrArray *library_history(Library *self)
{
    return self->history;
}

// The address without what every one has.
static const char *bare(const char *uri)
{
    const char *at = strstr(uri, "://");
    at = at != NULL ? at + 3 : uri;
    return g_str_has_prefix(at, "www.") ? at + 4 : at;
}

// Whether a word of the text begins so: "har" finds "Hills & Harbours", and "b"
// does not find "Debian".
static gboolean has_word(const char *text, const char *begin)
{
    for (const char *at = strstr(text, begin); at != NULL; at = strstr(at + 1, begin)) {
        if (at == text || !g_unichar_isalnum(g_utf8_get_char(g_utf8_prev_char(at))))
            return TRUE;
    }
    return FALSE;
}

GPtrArray *library_suggest(Library *self, const char *typed, guint most)
{
    GPtrArray *found = g_ptr_array_new();
    g_autofree char *folded = g_utf8_casefold(typed, -1);
    const char *start = bare(g_strstrip(folded));
    g_auto(GStrv) words = g_strsplit_set(start, " \t", -1);
    GPtrArray *const lists[] = {self->bookmarks, self->history};
    // The sites that begin so, and then what has every word.
    for (int pass = 0; *start != '\0' && pass < 2; ++pass) {
        for (gsize l = 0; l < G_N_ELEMENTS(lists); ++l) {
            for (guint i = 0; i < lists[l]->len && found->len < most; ++i) {
                LibraryEntry *entry = g_ptr_array_index(lists[l], i);
                g_autofree char *address = g_utf8_casefold(bare(entry->uri), -1);
                gboolean fits = g_str_has_prefix(address, start);
                if (pass == 1 && !fits) {
                    g_autofree char *title = g_utf8_casefold(entry->title, -1);
                    fits = TRUE;
                    for (char **word = words; fits && *word != NULL; ++word)
                        fits = has_word(address, *word) || has_word(title, *word);
                }
                // A page can be a bookmark and in the history.
                for (guint j = 0; fits && j < found->len; ++j)
                    fits = !g_str_equal(((LibraryEntry *)g_ptr_array_index(found, j))->uri, entry->uri);
                if (fits)
                    g_ptr_array_add(found, entry);
            }
        }
    }
    return found;
}

gboolean library_is_bookmarked(Library *self, const char *uri)
{
    return find(self->bookmarks, uri) >= 0;
}

void library_add_bookmark(Library *self, const char *uri, const char *title)
{
    if (uri == NULL || *uri == '\0' || library_is_bookmarked(self, uri))
        return;
    g_ptr_array_add(self->bookmarks, entry_new(uri, title, 0));
    self->bookmarks_wait = TRUE;
    // The person did this one by hand: at once.
    write_new(self);
    g_signal_emit(self, changed, 0);
}

void library_remove_bookmark(Library *self, const char *uri)
{
    const int at = find(self->bookmarks, uri);
    if (at < 0)
        return;
    g_ptr_array_remove_index(self->bookmarks, (guint)at);
    self->bookmarks_wait = TRUE;
    write_new(self);
    g_signal_emit(self, changed, 0);
}

void library_visit(Library *self, const char *uri, const char *title)
{
    if (uri == NULL || *uri == '\0')
        return;
    LibraryEntry *entry = entry_new(uri, title, g_get_real_time() / G_USEC_PER_SEC);
    const int at = find(self->history, uri);
    if (at >= 0)
        g_ptr_array_remove_index(self->history, (guint)at);
    g_ptr_array_insert(self->history, 0, entry);
    if (self->history->len > MOST_PAGES)
        g_ptr_array_set_size(self->history, MOST_PAGES);
    self->history_waits = TRUE;
    save_later(self);
    g_signal_emit(self, changed, 0);
}

void library_name(Library *self, const char *uri, const char *title)
{
    const int at = find(self->history, uri);
    if (at < 0 || title == NULL || *title == '\0')
        return;
    LibraryEntry *old = g_ptr_array_index(self->history, at);
    LibraryEntry *entry = entry_new(uri, title, old->when);
    if (g_strcmp0(old->title, entry->title) == 0) {
        entry_free(entry);
        return;
    }
    entry_free(old);
    self->history->pdata[at] = entry;
    self->history_waits = TRUE;
    save_later(self);
    g_signal_emit(self, changed, 0);
}

void library_forget_history(Library *self)
{
    g_ptr_array_set_size(self->history, 0);
    self->history_waits = TRUE;
    write_new(self);
    g_signal_emit(self, changed, 0);
}

void library_set_tabs(Library *self, const char *const *uris, int selected)
{
    if (selected == self->selected && g_strv_equal(uris, (const char *const *)self->tabs))
        return;
    g_strfreev(self->tabs);
    self->tabs = g_strdupv((char **)uris);
    self->selected = selected;
    self->tabs_wait = TRUE;
    save_later(self);
}

char **library_tabs(Library *self, int *selected)
{
    *selected = self->selected;
    return g_strdupv(self->tabs);
}
