/* The settings of org.mfruitos.System1.Settings: what each is, checking a
 * new value, reading it and changing it: with raspi-config, but for whether
 * the clock sets itself, which is systemd-timedated's (clock.h), what the
 * computer starts to, which is systemd's (boot.h), how a built-in panel is
 * turned, which is on the line of cmdline.txt (panel.h), and the keyboard
 * layout, which is in /etc/default/keyboard (keyboard.h).
 *
 * Reading and changing block until raspi-config ends: the service calls
 * them in a worker thread. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

typedef enum {
  SYSTEM_KIND_FLAG,      /* on or off: get_<function>, do_<function> 0|1 */
  SYSTEM_KIND_VNC,       /* on or off; on installs the server if it is missing */
  SYSTEM_KIND_SERIAL,    /* off, port or console */
  SYSTEM_KIND_BOOT_TO,   /* desktop or console, with systemd */
  SYSTEM_KIND_AUTOLOGIN, /* a person's name, or "" */
  SYSTEM_KIND_PANEL,     /* how a built-in panel is turned, in cmdline.txt */
  SYSTEM_KIND_KEYBOARD,  /* the keyboard layout, in /etc/default/keyboard */
  SYSTEM_KIND_COUNTRY,   /* the Wi-Fi country */
  SYSTEM_KIND_HOSTNAME,
  SYSTEM_KIND_TIMEZONE,
  SYSTEM_KIND_NETWORK_TIME,  /* on or off, with systemd-timedated */
} SystemKind;

typedef struct {
  const char *name;      /* on D-Bus: "i2c" */
  const char *label;     /* in messages: "I2C" */
  SystemKind kind;
  const char *function;  /* raspi-config's, for a flag: "i2c" */
  const char *action;    /* the polkit action that allows a change */
  gboolean restart;      /* takes effect after a restart */
} SystemSetting;

/* Every setting, in the order of the interface file; n gets how many. */
const SystemSetting *system_settings (gsize *n);
/* The setting called name, or NULL. */
const SystemSetting *system_setting_find (const char *name);
/* "b" or "s". */
const GVariantType *system_setting_type (const SystemSetting *setting);

/* value as the setting takes it (a Wi-Fi country in upper case), or NULL
 * with SYSTEM_ERROR_INVALID: the wrong type, or not a value it takes. */
GVariant *system_setting_check (const SystemConfig *config, const SystemSetting *setting, GVariant *value,
                                GError **error);

/* The setting's value. */
GVariant *system_setting_read (const SystemConfig *config, const SystemSetting *setting, GError **error);

/* Changes the setting to value, which system_setting_check gave, as caller
 * asked: reads it, runs raspi-config if it differs, and reads it back.
 * before and after get the values read. Fails with SYSTEM_ERROR_FAILED if
 * that fails or the value read back is not value. */
gboolean system_setting_write (const SystemConfig *config, const SystemCaller *caller,
                               const SystemSetting *setting, GVariant *value, GVariant **before,
                               GVariant **after, GError **error);

/* A value for a message: "on", "off", "not set" (""), or the string. */
char *system_setting_show (GVariant *value);

G_END_DECLS
