#include "config.h"

#include "passcode.h"

#include <pwd.h>

G_DEFINE_QUARK (mfruitos-system-error-quark, system_error)

const char *
system_error_dbus_name (const GError *error)
{
  if (error->domain == SYSTEM_ERROR)
    switch ((SystemError) error->code)
      {
      case SYSTEM_ERROR_INVALID: return "org.freedesktop.DBus.Error.InvalidArgs";
      case SYSTEM_ERROR_ACCESS_DENIED: return "org.freedesktop.DBus.Error.AccessDenied";
      case SYSTEM_ERROR_INTERACTIVE: return "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired";
      case SYSTEM_ERROR_CANCELLED: return SYSTEM_BUS_NAME ".Error.Cancelled";
      case SYSTEM_ERROR_FAILED: break;
      }
  return "org.freedesktop.DBus.Error.Failed";
}

static char *
under (const char *root, const char *path)
{
  return root != NULL && *root != '\0' ? g_build_filename (root, path, NULL) : g_strdup (path);
}

SystemConfig *
system_config_new (const char * const *envp)
{
  SystemConfig *config = g_new0 (SystemConfig, 1);
  const char *command = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_RASPI_CONFIG");
  config->raspi_config = g_new0 (char *, 2);
  config->raspi_config[0] = g_strdup (command != NULL && *command != '\0' ? command : "raspi-config");

  /* raspi-config reads what other programs print, in English. */
  config->environ = g_strdupv ((char **) envp);
  config->environ = g_environ_setenv (config->environ, "LC_ALL", "C.UTF-8", TRUE);
  for (const char * const *name = (const char * const[]) { "SUDO_USER", "SUDO_UID", "SUDO_GID", "SUDO_COMMAND",
                                                           "INTERACTIVE", NULL };
       *name != NULL; name++)
    config->environ = g_environ_unsetenv (config->environ, *name);

  const char *root = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_ROOT");
  config->root = g_strdup (root != NULL ? root : "");
  config->localtime = under (root, "/etc/localtime");
  config->timezone = under (root, "/etc/timezone");
  config->zoneinfo = under (root, "/usr/share/zoneinfo");
  config->passwd = under (root, "/etc/passwd");
  config->group = under (root, "/etc/group");
  config->shadow = under (root, "/etc/shadow");
  config->passcodes = under (root, SYSTEM_TRIES_FOLDER);
  config->passcode_memory = under (root, SYSTEM_TRIES_MEMORY);
  config->autologin = under (root, "/etc/systemd/system/getty@tty1.service.d/autologin.conf");
  config->cmdline = under (root, "/boot/firmware/cmdline.txt");
  config->keyboard = under (root, "/etc/default/keyboard");
  config->layouts = under (root, "/usr/share/X11/xkb/rules/evdev.lst");
  const char *setupcon = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_SETUPCON");
  config->setupcon = g_strdup (setupcon != NULL && *setupcon != '\0' ? setupcon : "setupcon");
  config->drm = under (root, "/sys/class/drm");
  config->wayvnc = under (root, "/usr/bin/wayvnc");
  const char *apt_get = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_APT_GET");
  config->apt_get = g_strdup (apt_get != NULL && *apt_get != '\0' ? apt_get : "apt-get");
  const char *gpasswd = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_GPASSWD");
  config->gpasswd = g_strdup (gpasswd != NULL && *gpasswd != '\0' ? gpasswd : "gpasswd");
  const char *vcgencmd = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_VCGENCMD");
  config->vcgencmd = g_strdup (vcgencmd != NULL && *vcgencmd != '\0' ? vcgencmd : "vcgencmd");

  const char *runtime = g_environ_getenv ((char **) envp, "RUNTIME_DIRECTORY");
  /* systemd gives several folders, separated by colons, when the unit asks
   * for several: the first is this one's. */
  g_auto (GStrv) folders = g_strsplit (runtime != NULL && *runtime != '\0' ? runtime : "/run/mfruitos-system", ":", 2);
  config->restart_file = g_build_filename (folders[0], "restart-needed", NULL);

  config->timeout = SYSTEM_DEFAULT_TIMEOUT;
  const char *timeout = g_environ_getenv ((char **) envp, "MFRUITOS_SYSTEM_TIMEOUT");
  guint64 seconds;
  if (timeout != NULL && g_ascii_string_to_unsigned (timeout, 10, 1, G_MAXUINT / 1000, &seconds, NULL))
    config->timeout = (guint) seconds;
  return config;
}

char *
system_config_path (const SystemConfig *config, const char *path)
{
  return under (config->root, path);
}

void
system_config_free (SystemConfig *config)
{
  g_strfreev (config->raspi_config);
  g_strfreev (config->environ);
  g_free (config->localtime);
  g_free (config->timezone);
  g_free (config->zoneinfo);
  g_free (config->root);
  g_free (config->passwd);
  g_free (config->group);
  g_free (config->shadow);
  g_free (config->passcodes);
  g_free (config->passcode_memory);
  g_free (config->autologin);
  g_free (config->cmdline);
  g_free (config->keyboard);
  g_free (config->layouts);
  g_free (config->setupcon);
  g_free (config->drm);
  g_free (config->wayvnc);
  g_free (config->apt_get);
  g_free (config->gpasswd);
  g_free (config->vcgencmd);
  g_free (config->restart_file);
  g_free (config);
}

SystemCaller *
system_caller_new (guint uid)
{
  SystemCaller *caller = g_new0 (SystemCaller, 1);
  caller->uid = uid;
  if (uid == 0)
    return caller;
  struct passwd entry, *found = NULL;
  char buffer[4096];
  if (getpwuid_r (uid, &entry, buffer, sizeof buffer, &found) == 0 && found != NULL)
    {
      caller->user = g_strdup (found->pw_name);
      caller->gid = found->pw_gid;
    }
  return caller;
}

void
system_caller_free (SystemCaller *caller)
{
  g_free (caller->user);
  g_free (caller);
}
