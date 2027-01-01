/* For who makes an app: docs/superpowers/specs/2027-01-01-app-tools-design.md. */
#pragma once

#include "apps.h"

/* Packs an app's folder into <name>-<version>.mfruitapp in the folder that the
 * person is in, if it would install. Returns the file's name, and the manifest
 * of what is in it. */
char *author_build (Apps *apps, const char *folder, AppManifest **manifest, GError **error);
