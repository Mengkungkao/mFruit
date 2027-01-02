// Bookmarks, history and open tabs, in a folder of the test's own.
#include "library.h"

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <string.h>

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

// By the writer's own thread, with no call that waits for it.
static void wait_for_bookmark(const char *own, const char *uri)
{
    g_autofree char *file = g_build_filename(own, "bookmarks.ini", NULL);
    for (int i = 0; i < 500; ++i) {
        g_autofree char *text = NULL;
        if (g_file_get_contents(file, &text, NULL, NULL) && strstr(text, uri) != NULL)
            return;
        g_usleep(10000);
    }
    g_error("%s was not written", uri);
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
    wait_for_bookmark(own, "https://b.example/");
    Library *after = library_new(own);
    g_assert_cmpuint(library_bookmarks(after)->len, ==, first + 2);
    g_assert_cmpstr(at(library_bookmarks(after), first)->title, ==, "A [1] = \xc3\xa4\nline");
    g_assert_cmpstr(at(library_bookmarks(after), first + 1)->title, ==, "https://b.example/");
    while (library_bookmarks(after)->len > 0) {
        g_autofree char *uri = g_strdup(at(library_bookmarks(after), 0)->uri);
        library_remove_bookmark(after, uri);
    }
    library_remove_bookmark(after, "https://nowhere.example/");
    library_save(after);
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
    library_save(after);
    Library *empty = library_new(own);
    g_assert_cmpuint(library_history(empty)->len, ==, 0);
    g_object_unref(library);
    g_object_unref(after);
    g_object_unref(empty);
}

static void suggestions(void)
{
    g_autofree char *own = g_build_filename(folder, "suggestions", NULL);
    Library *library = library_new(own);
    while (library_bookmarks(library)->len > 0) {
        g_autofree char *uri = g_strdup(at(library_bookmarks(library), 0)->uri);
        library_remove_bookmark(library, uri);
    }
    library_add_bookmark(library, "https://www.bread.example/", "Bread for Beginners");
    library_visit(library, "https://news.example/bread", "News");
    library_visit(library, "https://breakfast.example/", "Eggs");
    library_visit(library, "https://www.bread.example/", "Bread for Beginners");
    static const struct {
        const char *typed, *uris[4];
    } cases[] = {
        // The sites that begin so come first, and a page comes once.
        {"brea", {"https://www.bread.example/", "https://breakfast.example/", "https://news.example/bread"}},
        {"  BREAD ", {"https://www.bread.example/", "https://news.example/bread"}},
        {"https://www.bread", {"https://www.bread.example/", "https://news.example/bread"}},
        // Every word, in the name or the address.
        {"beginners bread", {"https://www.bread.example/"}},
        {"eggs", {"https://breakfast.example/"}},
        // From the beginning of a word.
        {"read", {NULL}},
        {"beg", {"https://www.bread.example/"}},
        {"cheese", {NULL}},
        {"", {NULL}},
        {"   ", {NULL}},
        {"https://", {NULL}},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); ++i) {
        g_autoptr(GPtrArray) found = library_suggest(library, cases[i].typed, 4);
        g_assert_cmpuint(found->len, ==, g_strv_length((char **)cases[i].uris));
        for (guint j = 0; j < found->len; ++j)
            g_assert_cmpstr(at(found, j)->uri, ==, cases[i].uris[j]);
    }
    g_autoptr(GPtrArray) one = library_suggest(library, "brea", 1);
    g_assert_cmpuint(one->len, ==, 1);
    g_object_unref(library);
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
    g_test_add_func("/library/suggestions", suggestions);
    g_test_add_func("/library/tabs", tabs);
    g_test_add_func("/library/torn", torn);
    const int result = g_test_run();
    remove_all(folder);
    g_free(folder);
    return result;
}
