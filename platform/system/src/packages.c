#include "packages.h"

#include "raspi.h"

#define CALL "apt-get clean"

gboolean
system_packages_clear (const SystemConfig *config, GError **error)
{
  const char *const argv[] = { config->apt_get, "clean", NULL };
  g_auto (GStrv) environ = g_environ_setenv (g_strdupv (config->environ), "DEBIAN_FRONTEND", "noninteractive", TRUE);
  int status;
  g_autofree char *out = NULL;
  g_autofree char *errors = NULL;
  if (!system_run (argv, CALL, environ, config->timeout, &status, &out, &errors, error))
    return FALSE;
  if (status == 0)
    return TRUE;
  if (*g_strstrip (errors) != '\0')
    g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, errors);
  else
    g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, CALL " failed with exit status %d", status);
  return FALSE;
}
