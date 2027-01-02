/* What mfruitos-system works with: the raspi-config command and its
 * environment, where the time zone is kept, how long raspi-config may run,
 * who can log in and who is logged in automatically, the VNC server, and
 * the system bus; who asked for a change; and the errors, with their D-Bus names. */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define SYSTEM_BUS_NAME "org.mfruitos.System1"
#define SYSTEM_OBJECT_PATH "/org/mfruitos/System1"
#define SYSTEM_SETTINGS "org.mfruitos.System1.Settings"
#define SYSTEM_POWER "org.mfruitos.System1.Power"
#define SYSTEM_STORAGE "org.mfruitos.System1.Storage"
#define SYSTEM_PASSCODE "org.mfruitos.System1.Passcode"
#define SYSTEM_PEOPLE "org.mfruitos.System1.People"
/* The polkit actions, in org.mfruitos.system1.policy. */
#define SYSTEM_ACTION "org.mfruitos.system1."

/* raspi-config may install a VNC server from the network: allow it time. */
#define SYSTEM_DEFAULT_TIMEOUT 900

typedef struct {
  char **raspi_config;  /* the command, as an argv: raspi-config */
  char **environ;       /* the environment raspi-config runs in */
  char *localtime;      /* /etc/localtime */
  char *timezone;       /* /etc/timezone */
  char *zoneinfo;       /* /usr/share/zoneinfo */
  char *passwd;         /* /etc/passwd */
  char *group;          /* /etc/group */
  char *shadow;         /* /etc/shadow */
  char *passcodes;      /* /var/lib/mfruitos-passcode */
  char *passcode_memory; /* /run/mfruitos-passcode */
  char *root;           /* "", or what is in the place of / in the tests */
  char *autologin;      /* the drop-in of getty@tty1.service that logs someone in */
  char *cmdline;        /* /boot/firmware/cmdline.txt */
  char *keyboard;       /* /etc/default/keyboard */
  char *layouts;        /* xkb-data's list of keyboard layouts */
  char *setupcon;       /* setupcon, which keeps the console's keyboard */
  char *drm;            /* /sys/class/drm, with the screens' plugs */
  char *wayvnc;         /* the VNC server: /usr/bin/wayvnc */
  char *apt_get;        /* apt-get */
  char *gpasswd;        /* gpasswd, which changes who is in a group */
  char *vcgencmd;       /* vcgencmd, which asks the firmware */
  char *restart_file;   /* where RestartNeeded is kept, in /run */
  guint timeout;        /* the seconds raspi-config may run */
  GDBusConnection *bus; /* the system bus; the service sets it, not its own */
} SystemConfig;

/* The configuration for the environment envp, which tests change with
 * $MFRUITOS_SYSTEM_RASPI_CONFIG (another raspi-config),
 * $MFRUITOS_SYSTEM_APT_GET (another apt-get), $MFRUITOS_SYSTEM_VCGENCMD
 * (another vcgencmd), $MFRUITOS_SYSTEM_SETUPCON (another setupcon),
 * $MFRUITOS_SYSTEM_GPASSWD (another gpasswd), $MFRUITOS_SYSTEM_ROOT (a folder that stands for / for
 * the files above) and $MFRUITOS_SYSTEM_TIMEOUT (seconds). RestartNeeded is kept in
 * $RUNTIME_DIRECTORY, which systemd gives, or /run/mfruitos-system. */
SystemConfig *system_config_new (const char * const *envp);
void system_config_free (SystemConfig *config);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (SystemConfig, system_config_free)
/* Where the file path is: below the folder that stands for /, if one does. */
char *system_config_path (const SystemConfig *config, const char *path);

/* Who asked for a change: raspi-config runs as for them, as `sudo
 * raspi-config` would (SUDO_USER). user is NULL for root. */
typedef struct {
  guint uid;
  guint gid;
  char *user;
} SystemCaller;

SystemCaller *system_caller_new (guint uid);
void system_caller_free (SystemCaller *caller);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (SystemCaller, system_caller_free)

typedef enum {
  SYSTEM_ERROR_INVALID,          /* org.freedesktop.DBus.Error.InvalidArgs */
  SYSTEM_ERROR_ACCESS_DENIED,    /* org.freedesktop.DBus.Error.AccessDenied */
  SYSTEM_ERROR_INTERACTIVE,      /* org.freedesktop.DBus.Error.InteractiveAuthorizationRequired */
  SYSTEM_ERROR_CANCELLED,        /* org.mfruitos.System1.Error.Cancelled */
  SYSTEM_ERROR_FAILED,           /* org.freedesktop.DBus.Error.Failed */
} SystemError;

#define SYSTEM_ERROR (system_error_quark ())
GQuark system_error_quark (void);
/* The D-Bus name an error goes out with: that of its code, as above; for
 * any other error, org.freedesktop.DBus.Error.Failed. (Most names are
 * GDBus's own, so they cannot be registered for this domain too.) */
const char *system_error_dbus_name (const GError *error);

G_END_DECLS
