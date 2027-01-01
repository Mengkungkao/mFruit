/* Folders: unpacked, copied and taken away. */
#pragma once

#include <gio/gio.h>

/* Unpacks an app, a tar file, into a folder that is there and empty. Refuses
 * what could be written outside it, and anything but files, folders and links
 * that stay inside. */
gboolean app_unpack (const char *package, const char *folder, GError **error);

/* Packs a folder into a file that app_unpack() reads: the same file for the same
 * content. Names that start with a dot, __pycache__ and *.mfruitapp stay out. */
gboolean app_pack (const char *folder, const char *package, GError **error);

/* Copies a folder to one that is not there yet, links as links. */
gboolean app_copy (const char *from, const char *to, GError **error);

/* Takes a file or a folder with all in it away; never follows a link. */
gboolean app_remove (const char *path, GError **error);

/* Returns once all that was written to the path's file system is on the disk. */
gboolean app_flush (const char *path, GError **error);

/* Where tests/ stops the program as a power cut would; nothing in the one that
 * is installed. */
#ifdef APP_TESTING
void app_step (void);
#else
#define app_step() ((void) 0)
#endif
