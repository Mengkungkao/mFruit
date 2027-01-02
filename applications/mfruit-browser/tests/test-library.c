// Bookmarks, history and open tabs, in a folder of the test's own.
#include "library.h"

#include <gio/gio.h>
#include <glib/gstdio.h>

static char *folder;

static const LibraryEntry *at(GPtrArray *list, guint i)
{
    g_assert_cmpuint(i, <, list->len);
    return g_ptr_array_index(list, i);
}

static void count(Library *library, gpointer data)
{
    ++*(int *)data;
}

static void bookmarks(void)
{
    g_autofree char *own = g_build_filename(folder, "bookmarks", NULL);
    Library *library = library_new(own);
    int changes = 0;
    g_signal_connect(library, "changed", G_CALLBACK(count), &changes);
    const guint first = library_bookmarks(library)->len;
    g_assert_cmpuint(first, >, 0);
    library_add_bookmark(library, "https://a.example/", "A [1] = \xc3\xa4\nline");
    library_add_bookmark(library, "https://a.example/", "again");
    library_add_bookmark(library, "https://b.example/", "");
    g_assert_cmpint(changes, ==, 2);
    g_assert_true(library_is_bookmarked(library, "https://a.example/"));
    // Without a word of the browser's end, as when the power goes.
    Library *after = library_new(own);
    g_assert_cmpuint(library_bookmarks(after)->len, ==, first + 2);
    g_assert_cmpstr(at(library_bookmarks(after), first)->title, ==, "A [1] = \xc3\xa4\nline");
    g_assert_cmpstr(at(library_bookmarks(after), first + 1)->title, ==, "https://b.example/");
    while (library_bookmarks(after)->len > 0) {
        g_autofree char *uri = g_strdup(at(library_bookmarks(after), 0)->uri);
        library_remove_bookmark(after, uri);
    }
    library_remove_bookmark(after, "https://nowhere.example/");
    // All gone stays all gone.
    Library *empty = library_new(own);
    g_assert_cmpuint(library_bookmarks(empty)->len, ==, 0);
    g_autofree char *file = g_build_filename(own, "bookmarks.ini", NULL);
    GStatBuf about;
    g_assert_cmpint(g_stat(file, &about), ==, 0);
    g_assert_cmpint(about.st_mode & 0777, ==, 0600);
    g_object_unref(library);
    g_object_unref(after);
    g_object_unref(empty);
}

static void history(void)
{
    g_autofree char *own = g_build_filename(folder, "history", NULL);
    Library *library = library_new(own);
    library_visit(library, "https://a.example/", "A");
    library_visit(library, "https://b.example/", "B");
    library_visit(library, "https://a.example/", "A, new name");
    library_visit(library, "", "nothing");
    library_name(library, "https://b.example/", "B, later");
    library_name(library, "https://nowhere.example/", "Nowhere");
    g_assert_cmpuint(library_history(library)->len, ==, 2);
    g_assert_cmpstr(at(library_history(library), 0)->title, ==, "A, new name");
    library_save(library);
    Library *after = library_new(own);
    g_assert_cmpuint(library_history(after)->len, ==, 2);
    g_assert_cmpstr(at(library_history(after), 1)->uri, ==, "https://b.example/");
    g_assert_cmpstr(at(library_history(after), 1)->title, ==, "B, later");
    g_assert_cmpint(at(library_history(after), 0)->when, >, 1600000000);
    for (int i = 0; i < 1100; ++i) {
        g_autofree char *uri = g_strdup_printf("https://%d.example/", i);
        library_visit(after, uri, uri);
    }
    g_assert_cmpuint(library_history(after)->len, ==, 1000);
    g_assert_cmpstr(at(library_history(after), 0)->uri, ==, "https://1099.example/");
    library_forget_history(after);
    Library *empty = library_new(own);
    g_assert_cmpuint(library_history(empty)->len, ==, 0);
    g_object_unref(library);
    g_object_unref(after);
    g_object_unref(empty);
}

static void tabs(void)
{
    g_autofree char *own = g_build_filename(folder, "tabs", NULL);
    Library *library = library_new(own);
    int selected = -1;
    g_auto(GStrv) none = library_tabs(library, &selected);
    g_assert_cmpuint(g_strv_length(none), ==, 0);
    library_set_tabs(library, (const char *const[]){"https://a.example/;x", "https://b.example/", NULL}, 1);
    g_object_unref(library);
    Library *after = library_new(own);
    g_auto(GStrv) some = library_tabs(after, &selected);
    g_assert_cmpuint(g_strv_length(some), ==, 2);
    g_assert_cmpstr(some[0], ==, "https://a.example/;x");
    g_assert_cmpint(selected, ==, 1);
    g_object_unref(after);
}

// A file that the power cut left empty or torn costs its own content only.
static void torn(void)
{
    g_autofree char *own = g_build_filename(folder, "torn", NULL);
    g_autofree char *tabs = g_build_filename(own, "tabs.ini", NULL);
    g_autofree char *pages = g_build_filename(own, "history.ini", NULL);
    g_assert_cmpint(g_mkdir(own, 0700), ==, 0);
    g_assert_true(g_file_set_contents(tabs, "", 0, NULL));
    g_assert_true(g_file_set_contents(pages, "[1]\nuri=https://a.example/\n[2", -1, NULL));
    g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*history.ini could not be read*");
    Library *library = library_new(own);
    g_test_assert_expected_messages();
    g_assert_cmpuint(library_bookmarks(library)->len, >, 0);
    library_visit(library, "https://b.example/", "B");
    library_save(library);
    Library *after = library_new(own);
    g_assert_cmpstr(at(library_history(after), 0)->uri, ==, "https://b.example/");
    g_object_unref(library);
    g_object_unref(after);
}

static void remove_all(const char *path)
{
    g_autoptr(GDir) dir = g_dir_open(path, 0, NULL);
    for (const char *name; dir != NULL && (name = g_dir_read_name(dir)) != NULL;) {
        g_autofree char *inner = g_build_filename(path, name, NULL);
        remove_all(inner);
    }
    g_remove(path);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    folder = g_dir_make_tmp("mfruit-browser-XXXXXX", NULL);
    g_test_add_func("/library/bookmarks", bookmarks);
    g_test_add_func("/library/history", history);
    g_test_add_func("/library/tabs", tabs);
    g_test_add_func("/library/torn", torn);
    const int result = g_test_run();
    remove_all(folder);
    g_free(folder);
    return result;
}
