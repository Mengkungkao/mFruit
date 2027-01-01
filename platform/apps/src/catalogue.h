/* mFruit OS's catalogue of apps: one signed file beside the APT archive
 * (build/catalogue/README.md). */
#pragma once

#include "apps.h"

typedef struct {
  AppManifest *manifest;
  char *url;
  char *sha256;
  gint64 size;
  char *icon;   /* its picture, in base64; "" without one */
} CatalogueApp;

/* Fetches the catalogue, and keeps it if a key of the archive's has signed it
 * and it is not older than the one that is kept. */
gboolean catalogue_refresh (Apps *apps, GError **error);

/* The apps in the one that is kept: CatalogueApp. */
GPtrArray *catalogue_load (Apps *apps, GError **error);
const CatalogueApp *catalogue_find (GPtrArray *catalogue, const char *id);

/* The app's picture, as a file in the person's cache; "" without one. */
char *catalogue_icon (const CatalogueApp *app);

/* Whether an address is one for the catalogue: https://, as build/catalogue/ has
 * it. */
gboolean catalogue_url_is_valid (const char *url);

/* The SHA-256 of what is at an address; what it fetched is taken away. */
char *catalogue_look_at (const char *url, GError **error);

/* Fetches an app to a file of its own, and returns its path if it is the one
 * that the catalogue means. */
char *catalogue_download (const CatalogueApp *app, GError **error);
