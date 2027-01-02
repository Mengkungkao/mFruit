// What a person types into the address bar, and what the bar shows. It knows
// nothing of windows: see tests/test-address.c.
#pragma once

#include <glib.h>

// The address to open for what was typed: the address itself, with https if
// it has no scheme, or a search for the words. NULL if nothing was typed.
char *address_from_typed(const char *typed);

// Only these are opened when typed or clicked. Everything else, such as
// javascript:, is words to search for, or is left alone.
gboolean address_is_web(const char *uri);

// What the bar shows while nobody types: the site's name.
char *address_shown(const char *uri);

// Nobody else can read or change what is sent and shown.
gboolean address_is_secure(const char *uri);

// The address is on this computer or in this home.
gboolean address_is_local(const char *uri);
