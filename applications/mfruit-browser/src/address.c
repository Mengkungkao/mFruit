#include "address.h"

#include <gio/gio.h>
#include <libpsl.h>
#include <string.h>

static const char search[] = "https://duckduckgo.com/?q=";

static gboolean all_digits(const char *text)
{
    return *text != '\0' && strspn(text, "0123456789") == strlen(text);
}

// The part up to the path, the question or the anchor.
static char *authority_of(const char *text)
{
    return g_strndup(text, strcspn(text, "/?#"));
}

// Splits "host:port", and tells whether the port is one.
static gboolean split_port(const char *authority, char **host, gboolean *with_port)
{
    const char *from = *authority == '[' ? strchr(authority, ']') : authority;
    const char *colon = from != NULL ? strchr(from, ':') : NULL;
    *with_port = colon != NULL;
    if (colon == NULL) {
        *host = g_strdup(authority);
        return from != NULL;
    }
    *host = g_strndup(authority, colon - authority);
    return all_digits(colon + 1) && strlen(colon + 1) <= 5;
}

static gboolean is_number(const char *host)
{
    g_autofree char *inner = NULL;
    const size_t length = strlen(host);
    if (length > 2 && host[0] == '[' && host[length - 1] == ']')
        inner = g_strndup(host + 1, length - 2);
    else if (strchr(host, ':') != NULL)
        return FALSE;
    return g_hostname_is_ip_address(inner != NULL ? inner : host);
}

static gboolean is_home_name(const char *host)
{
    return g_ascii_strcasecmp(host, "localhost") == 0 || g_str_has_suffix(host, ".localhost")
        || g_str_has_suffix(host, ".local") || g_str_has_suffix(host, ".lan") || g_str_has_suffix(host, ".home.arpa");
}

static gboolean is_name(const char *host)
{
    if (*host == '\0' || *host == '.' || *host == '-' || strstr(host, "..") != NULL)
        return FALSE;
    for (const char *at = host; *at != '\0'; at = g_utf8_next_char(at)) {
        const gunichar c = g_utf8_get_char(at);
        if (!g_unichar_isalnum(c) && c != '.' && c != '-')
            return FALSE;
    }
    return TRUE;
}

// The name ends in an ending that the internet has: "notes.txt" does not.
static gboolean has_known_ending(const char *host)
{
    g_autofree char *name = g_str_has_suffix(host, ".") ? g_strndup(host, strlen(host) - 1) : g_strdup(host);
    const char *dot = strrchr(name, '.');
    if (dot == NULL)
        return FALSE;
    g_autofree char *ending = g_hostname_to_ascii(dot + 1);
    if (ending == NULL || *ending == '\0')
        return FALSE;
    g_autofree char *lower = g_ascii_strdown(ending, -1);
    return psl_is_public_suffix2(psl_builtin(), lower, PSL_TYPE_ICANN | PSL_TYPE_NO_STAR_RULE);
}

gboolean address_is_web(const char *uri)
{
    return uri != NULL
        && (g_ascii_strncasecmp(uri, "https://", 8) == 0 || g_ascii_strncasecmp(uri, "http://", 7) == 0);
}

static char *search_for(const char *words)
{
    g_autofree char *escaped = g_uri_escape_string(words, NULL, FALSE);
    return g_strconcat(search, escaped, NULL);
}

char *address_from_typed(const char *typed)
{
    g_autofree char *text = g_utf8_make_valid(typed != NULL ? typed : "", -1);
    g_strstrip(text);
    if (*text == '\0')
        return NULL;
    if (address_is_web(text)) {
        // "https://" alone, or with words behind it, is no address.
        g_autofree char *site = authority_of(strstr(text, "://") + 3);
        if (*site == '\0' || strpbrk(site, " \t") != NULL)
            return search_for(text);
        return g_uri_escape_string(text, G_URI_RESERVED_CHARS_ALLOWED_IN_PATH "?#[]%", TRUE);
    }
    if (g_str_has_prefix(text, "file:///"))
        return g_strdup(text);
    if (strpbrk(text, " \t\n") != NULL)
        return search_for(text);

    g_autofree char *authority = authority_of(text);
    g_autofree char *host = NULL;
    gboolean with_port = FALSE;
    if (!split_port(authority, &host, &with_port))
        return search_for(text);
    // A computer at home, with its port. "12:30" is a time.
    const gboolean with_home_port = with_port && !all_digits(host) && !has_known_ending(host);
    // At home there are often no certificates.
    if (is_number(host) || (is_name(host) && (is_home_name(host) || with_home_port)))
        return g_strconcat("http://", text, NULL);
    // "pi/" is a computer of this name, "pi" is a word.
    if (is_name(host) && strchr(host, '.') == NULL && g_strcmp0(text + strlen(authority), "/") == 0)
        return g_strconcat("http://", text, NULL);
    if (is_name(host) && has_known_ending(host))
        return g_strconcat("https://", text, NULL);
    return search_for(text);
}

char *address_shown(const char *uri)
{
    if (uri == NULL || *uri == '\0' || g_str_has_prefix(uri, "about:"))
        return g_strdup("");
    g_autoptr(GUri) parsed = g_uri_parse(uri, G_URI_FLAGS_PARSE_RELAXED | G_URI_FLAGS_NON_DNS, NULL);
    const char *host = parsed != NULL ? g_uri_get_host(parsed) : NULL;
    if (host == NULL || *host == '\0') {
        // A file: its name.
        g_autofree char *path = parsed != NULL ? g_path_get_basename(g_uri_get_path(parsed)) : NULL;
        return path != NULL && *path != '\0' ? g_steal_pointer(&path) : g_strdup(uri);
    }
    return g_strdup(g_str_has_prefix(host, "www.") && strchr(host + 4, '.') != NULL ? host + 4 : host);
}

gboolean address_is_secure(const char *uri)
{
    return uri != NULL && g_ascii_strncasecmp(uri, "https://", 8) == 0;
}

gboolean address_is_local(const char *uri)
{
    g_autoptr(GUri) parsed = uri != NULL ? g_uri_parse(uri, G_URI_FLAGS_PARSE_RELAXED | G_URI_FLAGS_NON_DNS, NULL) : NULL;
    const char *host = parsed != NULL ? g_uri_get_host(parsed) : NULL;
    if (host == NULL || *host == '\0')
        return parsed != NULL;
    if (is_home_name(host) || strchr(host, '.') == NULL)
        return TRUE;
    g_autoptr(GInetAddress) number = g_inet_address_new_from_string(host);
    return number != NULL
        && (g_inet_address_get_is_loopback(number) || g_inet_address_get_is_site_local(number)
            || g_inet_address_get_is_link_local(number));
}
