/* An app's manifest.json, by the rules of platform/api/manifest.schema.json. */
#pragma once

#include <gio/gio.h>
#include <json-glib/json-glib.h>

#define APP_ERROR (app_error_quark ())
GQuark app_error_quark (void);

typedef struct {
  char *id;
  char *name;
  char *description;  /* "" without one */
  char *version;
  char *category;
  char *entrypoint;
  char *icon;
  GStrv permissions;
  char *minimum_os_version;
  GStrv editions;
  GStrv boards;
  GStrv ports;        /* "8080/tcp" */
} AppManifest;

void app_manifest_free (AppManifest *manifest);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (AppManifest, app_manifest_free)

/* What a manifest says, without looking for any file. */
AppManifest *app_manifest_parse (JsonObject *object, GError **error);

/* manifest.json in an app's folder, whose entrypoint and icon must be there. */
AppManifest *app_manifest_load (const char *folder, GError **error);

gboolean app_id_is_valid (const char *id);

/* Below, equal or above 0, as strcmp(); 1.0 is 1.0.0. */
int app_version_compare (const char *a, const char *b);

/* Whether the app is for this computer. root goes before the paths of the
 * files that say what it is. */
gboolean app_manifest_fits (const AppManifest *manifest, const char *root, GError **error);
