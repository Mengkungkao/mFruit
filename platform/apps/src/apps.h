/* The person's installed apps: docs/superpowers/specs/2026-12-31-app-format-design.md.
 *
 * An app's file "state" says which version is used and is replaced in one
 * rename. Everything else is made before it, or can be made again from it. */
#pragma once

#include "manifest.h"

typedef struct {
  char *folder;     /* with a folder for each app */
  char *entries;    /* where the desktop files go */
  char *root;       /* before the paths of the system's files; "" */
  char *program;    /* mfruit-app, for the desktop files */
  guint trial_ms;   /* how long a new version has to run */
} Apps;

Apps *apps_new (void);
void apps_free (Apps *apps);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Apps, apps_free)

typedef struct {
  char *id;
  char *current;     /* the folder of the version in use, in versions/ */
  char *previous;    /* "" without one */
  gboolean trial;    /* it still has to show that it starts */
  gboolean restore;  /* the data of before the update is to be put back */
} AppState;

void app_state_free (AppState *state);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (AppState, app_state_free)

/* NULL when it is not installed. */
AppState *apps_get_state (Apps *apps, const char *id, GError **error);
AppManifest *apps_get_manifest (Apps *apps, const AppState *state, GError **error);
char *apps_get_data (Apps *apps, const char *id);
char *apps_get_icon (Apps *apps, const AppState *state, const AppManifest *manifest);
/* The IDs, in order. */
GStrv apps_list (Apps *apps);

/* Asked before an app is put in; old is NULL for a new one. */
typedef gboolean (*AppsAsk) (const AppManifest *manifest, const AppManifest *old, gpointer data);

/* Installs an app, or updates it when update_only or it is there. */
gboolean apps_install (Apps *apps, const char *package, gboolean update_only, AppsAsk ask, gpointer data, GError **error);
/* Uses the version before again, with the data of today. */
gboolean apps_roll_back (Apps *apps, const char *id, GError **error);
gboolean apps_uninstall (Apps *apps, const char *id, gboolean delete_data, GError **error);

/* Becomes the program of the app in a folder, with what an app is told. Returns
 * only if it could not. */
void apps_start (const AppManifest *manifest, const char *folder, const char *data, char **arguments);
/* Becomes the app, or stays with it when its version is new. Returns the exit
 * status, and only if it did not become it. */
int apps_run (Apps *apps, const char *id, char **arguments);
