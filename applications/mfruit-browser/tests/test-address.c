// What was typed: an address or words to search for, and what the bar shows.
#include "address.h"

#define SEARCH "https://duckduckgo.com/?q="

static void typed(void)
{
    static const char *const cases[][2] = {
        // Addresses, with and without what people leave out.
        {"debian.org", "https://debian.org"},
        {"  www.debian.org/releases ", "https://www.debian.org/releases"},
        {"https://debian.org/a?b=c#d", "https://debian.org/a?b=c#d"},
        {"http://debian.org", "http://debian.org"},
        {"HTTPS://Debian.org", "HTTPS://Debian.org"},
        {"bbc.co.uk", "https://bbc.co.uk"},
        {"münchen.de", "https://münchen.de"},
        {"example.com:8443/x", "https://example.com:8443/x"},
        {"https://de.wikipedia.org/wiki/K%C3%B6ln", "https://de.wikipedia.org/wiki/K%C3%B6ln"},
        {"https://example.com/two words", "https://example.com/two%20words"},
        // At home.
        {"localhost:3000", "http://localhost:3000"},
        {"192.168.1.1", "http://192.168.1.1"},
        {"192.168.1.1:8080/admin", "http://192.168.1.1:8080/admin"},
        {"[::1]:8000", "http://[::1]:8000"},
        {"printer.local", "http://printer.local"},
        {"pi:8080", "http://pi:8080"},
        {"pi/", "http://pi/"},
        {"file:///home/me/page.html", "file:///home/me/page.html"},
        // Words.
        {"pi", SEARCH "pi"},
        {"how to bake bread", SEARCH "how%20to%20bake%20bread"},
        {"notes.txt", SEARCH "notes.txt"},
        {"node.js", SEARCH "node.js"},
        {"1+1", SEARCH "1%2B1"},
        {"3.14", SEARCH "3.14"},
        {"a&b=c#d", SEARCH "a%26b%3Dc%23d"},
        {"who owns debian.org", SEARCH "who%20owns%20debian.org"},
        {"hello...", SEARCH "hello..."},
        {"time 12:30", SEARCH "time%2012%3A30"},
        {"12:30", SEARCH "12%3A30"},
        {"wer/wie", SEARCH "wer%2Fwie"},
        {"https://", SEARCH "https%3A%2F%2F"},
        // Code is never run.
        {"javascript:alert(1)", SEARCH "javascript%3Aalert%281%29"},
        {"data:text/html,x", SEARCH "data%3Atext%2Fhtml%2Cx"},
        // Somebody's name and password before the site's name.
        {"user@example.com", SEARCH "user%40example.com"},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); ++i) {
        g_autofree char *uri = address_from_typed(cases[i][0]);
        g_test_message("%s", cases[i][0]);
        g_assert_cmpstr(uri, ==, cases[i][1]);
    }
    g_assert_null(address_from_typed(NULL));
    g_assert_null(address_from_typed(""));
    g_assert_null(address_from_typed("  \t"));
}

static void shown(void)
{
    static const char *const cases[][2] = {
        {"https://www.debian.org/releases", "debian.org"},
        {"https://de.wikipedia.org/wiki/Pi", "de.wikipedia.org"},
        {"http://192.168.1.1/", "192.168.1.1"},
        {"https://www.com/", "www.com"},
        // The site is what comes after the @, whatever stands before it.
        {"https://debian.org@bad.example/", "bad.example"},
        {"file:///home/me/page.html", "page.html"},
        {"about:blank", ""},
        {"", ""},
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); ++i) {
        g_autofree char *text = address_shown(cases[i][0]);
        g_test_message("%s", cases[i][0]);
        g_assert_cmpstr(text, ==, cases[i][1]);
    }
}

static void secure(void)
{
    g_assert_true(address_is_secure("https://debian.org"));
    g_assert_false(address_is_secure("http://debian.org"));
    g_assert_false(address_is_secure(NULL));
    g_assert_true(address_is_local("http://192.168.1.1/"));
    g_assert_true(address_is_local("http://pi/"));
    g_assert_true(address_is_local("http://127.0.0.1:80/"));
    g_assert_true(address_is_local("file:///x"));
    g_assert_false(address_is_local("http://debian.org/"));
    g_assert_false(address_is_local("http://8.8.8.8/"));
    g_assert_true(address_is_web("http://debian.org"));
    g_assert_false(address_is_web("javascript:alert(1)"));
    g_assert_false(address_is_web("file:///etc/passwd"));
    g_assert_false(address_is_web(NULL));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/address/typed", typed);
    g_test_add_func("/address/shown", shown);
    g_test_add_func("/address/secure", secure);
    return g_test_run();
}
