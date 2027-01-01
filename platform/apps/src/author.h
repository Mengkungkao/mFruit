/* For who makes an app: docs/superpowers/specs/2027-01-01-app-tools-design.md. */
#pragma once

#include "apps.h"

/* Makes a folder with a small app that works, in the folder that the person is
 * in. Returns its name. */
char *author_new (const char *id, const char *name, GError **error);

/* Becomes the app in a folder, without installing it. Its data is not that of
 * the installed app. Returns only if it could not. */
void author_try (Apps *apps, const char *folder, char **arguments, GError **error);

/* Packs an app's folder into <name>-<version>.mfruitapp in the folder that the
 * person is in, if it would install. Returns the file's name, and the manifest
 * of what is in it. */
char *author_build (Apps *apps, const char *folder, AppManifest **manifest, GError **error);

/* Compares an app's file with what is at an address. Returns what to do next to
 * have it in mFruit OS's catalogue, with a link. */
char *author_publish (Apps *apps, const char *package, const char *url, GError **error);
