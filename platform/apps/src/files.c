#define _GNU_SOURCE
#include "files.h"

#include "manifest.h"

#include <archive.h>
#include <archive_entry.h>
#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MOST_ENTRIES 100000
#define MOST_BYTES (G_GINT64_CONSTANT (2) << 30)

#ifdef APP_TESTING
void
app_step (void)
{
  static int steps = 0;
  const char *stop = g_getenv ("MFRUIT_APP_STOP");
  if (stop != NULL && ++steps == atoi (stop))
    _exit (99);
}
#endif

static gboolean
fail (GError **error, const char *what, const char *path)
{
  const int number = errno;
  g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (number), "cannot %s %s: %s", what, path, g_strerror (number));
  return FALSE;
}

/* The name without "./", or NULL when it could lead out of the folder. "" is
 * the folder itself. */
static char *
clean_name (const char *name)
{
  if (name == NULL || name[0] == '/' || !g_utf8_validate (name, -1, NULL))
    return NULL;
  g_auto (GStrv) parts = g_strsplit (name, "/", -1);
  g_autoptr (GStrvBuilder) kept = g_strv_builder_new ();
  for (guint i = 0; parts[i] != NULL; i++)
    {
      if (g_str_equal (parts[i], ".."))
        return NULL;
      if (parts[i][0] != '\0' && !g_str_equal (parts[i], "."))
        g_strv_builder_add (kept, parts[i]);
    }
  g_auto (GStrv) clean = g_strv_builder_end (kept);
  return g_strjoinv ("/", clean);
}

/* Whether a link at this clean name stays in the folder. No part of its target
 * may be a link itself: then ".." would lead elsewhere. */
static gboolean
link_stays (const char *name, const char *target, GHashTable *links)
{
  if (target == NULL || target[0] == '/' || target[0] == '\0')
    return FALSE;
  g_autoptr (GPtrArray) at = g_ptr_array_new_with_free_func (g_free);
  g_auto (GStrv) from = g_strsplit (name, "/", -1);
  for (guint i = 0; from[i] != NULL && from[i + 1] != NULL; i++)
    g_ptr_array_add (at, g_strdup (from[i]));
  g_auto (GStrv) parts = g_strsplit (target, "/", -1);
  for (guint i = 0; parts[i] != NULL; i++)
    {
      if (parts[i][0] == '\0' || g_str_equal (parts[i], "."))
        continue;
      if (!g_str_equal (parts[i], ".."))
        {
          g_ptr_array_add (at, g_strdup (parts[i]));
          continue;
        }
      g_autoptr (GString) here = g_string_new (NULL);
      for (guint j = 0; j < at->len; j++)
        g_string_append_printf (here, "%s%s", j > 0 ? "/" : "", (const char *) at->pdata[j]);
      if (at->len == 0 || g_hash_table_contains (links, here->str))
        return FALSE;
      g_ptr_array_remove_index (at, at->len - 1);
    }
  return TRUE;
}

static gboolean
write_entry (struct archive *archive, const char *path, mode_t mode, gint64 *left, GError **error)
{
  const int fd = open (path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode);
  if (fd < 0)
    return fail (error, "write", path);
  const void *block;
  size_t size;
  la_int64_t offset;
  int result;
  gboolean good = TRUE;
  while (good && (result = archive_read_data_block (archive, &block, &size, &offset)) == ARCHIVE_OK)
    {
      if ((*left -= size) < 0)
        {
          g_set_error (error, APP_ERROR, 0, "the app is larger than 2 GB");
          good = FALSE;
        }
      for (size_t done = 0; good && done < size;)
        {
          const ssize_t written = pwrite (fd, (const char *) block + done, size - done, offset + done);
          if (written < 0 && errno != EINTR)
            good = fail (error, "write", path);
          else if (written > 0)
            done += written;
        }
    }
  if (good && result != ARCHIVE_EOF)
    {
      g_set_error (error, APP_ERROR, 0, "the app's file is damaged: %s", archive_error_string (archive));
      good = FALSE;
    }
  if (close (fd) != 0 && good)
    good = fail (error, "write", path);
  return good;
}

static gboolean
unpack_all (struct archive *archive, const char *folder, GError **error)
{
  g_autoptr (GHashTable) links = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  gint64 left = MOST_BYTES;
  struct archive_entry *entry;
  int result;
  for (guint count = 0; (result = archive_read_next_header (archive, &entry)) == ARCHIVE_OK; count++)
    {
      const char *given = archive_entry_pathname_utf8 (entry);
      g_autofree char *name = clean_name (given);
      if (name == NULL || count >= MOST_ENTRIES)
        {
          g_set_error (error, APP_ERROR, 0, "the app has %s", name != NULL ? "too many files"
                                                                            : "a file that would not be in its folder");
          return FALSE;
        }
      g_autofree char *path = g_build_filename (folder, name, NULL);
      g_autofree char *parent = g_path_get_dirname (path);
      const mode_t type = archive_entry_filetype (entry);
      if (type == AE_IFDIR && archive_entry_hardlink (entry) == NULL)
        {
          if (g_mkdir_with_parents (path, 0755) != 0)
            return fail (error, "make", path);
          continue;
        }
      if (name[0] == '\0' || archive_entry_hardlink (entry) != NULL || (type != AE_IFREG && type != AE_IFLNK)
          || g_hash_table_contains (links, name))
        {
          g_set_error (error, APP_ERROR, 0, "the app has something that is no file, folder or link: %s", given);
          return FALSE;
        }
      if (g_mkdir_with_parents (parent, 0755) != 0)
        return fail (error, "make", parent);
      /* Links come last: nothing is ever written through one. */
      if (type == AE_IFLNK)
        g_hash_table_insert (links, g_steal_pointer (&name), g_strdup (archive_entry_symlink_utf8 (entry)));
      else if (!write_entry (archive, path, archive_entry_perm (entry) & 0111 ? 0755 : 0644, &left, error))
        return FALSE;
      if (count == 0)
        app_step ();
    }
  if (result != ARCHIVE_EOF)
    {
      g_set_error (error, APP_ERROR, 0, "the app's file is damaged, or is no tar file: %s", archive_error_string (archive));
      return FALSE;
    }
  GHashTableIter iter;
  gpointer name, target;
  g_hash_table_iter_init (&iter, links);
  while (g_hash_table_iter_next (&iter, &name, &target))
    if (!link_stays (name, target, links))
      {
        g_set_error (error, APP_ERROR, 0, "the app has a link that leads out of it: %s", (const char *) name);
        return FALSE;
      }
  g_hash_table_iter_init (&iter, links);
  while (g_hash_table_iter_next (&iter, &name, &target))
    {
      g_autofree char *path = g_build_filename (folder, name, NULL);
      if (symlink (target, path) != 0)
        return fail (error, "make the link", path);
    }
  return TRUE;
}

gboolean
app_unpack (const char *package, const char *folder, GError **error)
{
  struct archive *archive = archive_read_new ();
  archive_read_support_format_tar (archive);
  archive_read_support_filter_gzip (archive);
  archive_read_support_filter_xz (archive);
  archive_read_support_filter_zstd (archive);
  gboolean good = archive_read_open_filename (archive, package, 64 * 1024) == ARCHIVE_OK;
  if (!good)
    g_set_error (error, APP_ERROR, 0, "cannot read %s: %s", package, archive_error_string (archive));
  else
    good = unpack_all (archive, folder, error);
  archive_read_free (archive);
  return good;
}

static gboolean
stays_out (const char *name)
{
  return name[0] == '.' || g_str_equal (name, "__pycache__") || g_str_has_suffix (name, ".mfruitapp");
}

static gboolean
pack_fail (struct archive *archive, GError **error)
{
  g_set_error (error, APP_ERROR, 0, "cannot write the app's file: %s", archive_error_string (archive));
  return FALSE;
}

static gboolean
pack_content (struct archive *archive, const char *path, gint64 size, GError **error)
{
  const int fd = open (path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0)
    return fail (error, "read", path);
  g_autofree char *block = g_malloc (64 * 1024);
  gboolean good = TRUE;
  while (good && size > 0)
    {
      const ssize_t length = read (fd, block, MIN (size, 64 * 1024));
      if (length < 0 && errno == EINTR)
        continue;
      if (length < 0)
        good = fail (error, "read", path);
      else if (length == 0)
        {
          g_set_error (error, APP_ERROR, 0, "%s became shorter while it was read", path);
          good = FALSE;
        }
      else if (archive_write_data (archive, block, length) != length)
        good = pack_fail (archive, error);
      size -= length;
    }
  close (fd);
  return good;
}

static int
compare_names (const void *a, const void *b)
{
  return strcmp (*(const char * const *) a, *(const char * const *) b);
}

/* What is in a folder; inside is its name in the app, "" for the app's own. */
static gboolean
pack_folder (struct archive *archive, const char *folder, const char *inside, GError **error)
{
  g_autoptr (GDir) dir = g_dir_open (folder, 0, error);
  if (dir == NULL)
    return FALSE;
  g_autoptr (GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
  const char *found;
  while ((found = g_dir_read_name (dir)) != NULL)
    if (!stays_out (found))
      g_ptr_array_add (names, g_strdup (found));
  g_ptr_array_sort (names, compare_names);

  for (guint i = 0; i < names->len; i++)
    {
      g_autofree char *path = g_build_filename (folder, names->pdata[i], NULL);
      g_autofree char *name = inside[0] != '\0' ? g_strconcat (inside, "/", names->pdata[i], NULL)
                                                 : g_strdup (names->pdata[i]);
      struct stat info;
      if (lstat (path, &info) != 0)
        return fail (error, "read", path);
      const gboolean is_link = S_ISLNK (info.st_mode);
      g_autofree char *target = is_link ? g_file_read_link (path, error) : NULL;
      if (is_link && target == NULL)
        return FALSE;
      if ((!is_link && !S_ISREG (info.st_mode) && !S_ISDIR (info.st_mode)) || !g_utf8_validate (name, -1, NULL)
          || (is_link && !g_utf8_validate (target, -1, NULL)))
        {
          g_autofree char *shown = g_filename_display_name (name);
          g_set_error (error, APP_ERROR, 0, "the app has something that is no file, folder or link: %s", shown);
          return FALSE;
        }
      /* Nothing of when, where and by whom: the time stays 0, and the owner. */
      struct archive_entry *entry = archive_entry_new ();
      archive_entry_update_pathname_utf8 (entry, name);
      archive_entry_set_filetype (entry, info.st_mode & S_IFMT);
      archive_entry_set_perm (entry, S_ISREG (info.st_mode) && !(info.st_mode & 0100) ? 0644 : 0755);
      archive_entry_set_mtime (entry, 0, 0);
      archive_entry_set_size (entry, S_ISREG (info.st_mode) ? info.st_size : 0);
      if (is_link)
        archive_entry_update_symlink_utf8 (entry, target);
      const gboolean begun = archive_write_header (archive, entry) == ARCHIVE_OK;
      archive_entry_free (entry);
      if (!begun)
        return pack_fail (archive, error);
      if (S_ISREG (info.st_mode) && !pack_content (archive, path, info.st_size, error))
        return FALSE;
      if (S_ISDIR (info.st_mode) && !pack_folder (archive, path, name, error))
        return FALSE;
    }
  return TRUE;
}

gboolean
app_pack (const char *folder, const char *package, GError **error)
{
  struct archive *archive = archive_write_new ();
  archive_write_set_format_pax_restricted (archive);
  archive_write_add_filter_gzip (archive);
  archive_write_set_filter_option (archive, "gzip", "timestamp", NULL);
  gboolean good = archive_write_open_filename (archive, package) == ARCHIVE_OK || pack_fail (archive, error);
  good = good && pack_folder (archive, folder, "", error);
  if (archive_write_close (archive) != ARCHIVE_OK && good)
    good = pack_fail (archive, error);
  archive_write_free (archive);
  return good;
}

gboolean
app_copy (const char *from, const char *to, GError **error)
{
  struct stat info;
  if (lstat (from, &info) != 0)
    return fail (error, "read", from);
  if (S_ISDIR (info.st_mode))
    {
      if (mkdir (to, 0700) != 0)
        return fail (error, "make", to);
      g_autoptr (GDir) dir = g_dir_open (from, 0, error);
      if (dir == NULL)
        return FALSE;
      const char *name;
      while ((name = g_dir_read_name (dir)) != NULL)
        {
          g_autofree char *inner = g_build_filename (from, name, NULL);
          g_autofree char *copy = g_build_filename (to, name, NULL);
          if (!app_copy (inner, copy, error))
            return FALSE;
        }
      if (chmod (to, info.st_mode & 07777) != 0)
        return fail (error, "set the mode of", to);
      return TRUE;
    }
  /* A socket or a pipe holds nothing. */
  if (!S_ISREG (info.st_mode) && !S_ISLNK (info.st_mode))
    return TRUE;
  g_autoptr (GFile) source = g_file_new_for_path (from);
  g_autoptr (GFile) copy = g_file_new_for_path (to);
  return g_file_copy (source, copy, G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_ALL_METADATA, NULL, NULL, NULL, error);
}

gboolean
app_remove (const char *path, GError **error)
{
  struct stat info;
  if (lstat (path, &info) != 0)
    return errno == ENOENT || fail (error, "read", path);
  if (!S_ISDIR (info.st_mode))
    return unlink (path) == 0 || fail (error, "remove", path);
  if ((info.st_mode & 0700) != 0700)
    chmod (path, 0700);
  g_autoptr (GDir) dir = g_dir_open (path, 0, error);
  if (dir == NULL)
    return FALSE;
  const char *name;
  while ((name = g_dir_read_name (dir)) != NULL)
    {
      g_autofree char *inner = g_build_filename (path, name, NULL);
      if (!app_remove (inner, error))
        return FALSE;
    }
  return rmdir (path) == 0 || fail (error, "remove", path);
}

gboolean
app_flush (const char *path, GError **error)
{
  const int fd = open (path, O_RDONLY | O_CLOEXEC);
  const gboolean good = fd >= 0 && syncfs (fd) == 0;
  if (!good)
    fail (error, "write to the disk", path);
  if (fd >= 0)
    close (fd);
  return good;
}
