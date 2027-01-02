#include "settings.h"

#include "boot.h"
#include "clock.h"
#include "keyboard.h"
#include "panel.h"
#include "raspi.h"
#include "timezone.h"

#include <string.h>

#define PI SYSTEM_ACTION "raspberry-pi"

static const SystemSetting SETTINGS[] = {
  { "hostname", "the hostname", SYSTEM_KIND_HOSTNAME, NULL, SYSTEM_ACTION "set-hostname", TRUE },
  { "timezone", "the time zone", SYSTEM_KIND_TIMEZONE, NULL, SYSTEM_ACTION "set-timezone", FALSE },
  { "networkTime", "setting the clock from the network", SYSTEM_KIND_NETWORK_TIME, NULL, SYSTEM_ACTION "set-time",
    FALSE },
  { "keyboardLayout", "the keyboard layout", SYSTEM_KIND_KEYBOARD, NULL, SYSTEM_ACTION "set-keyboard", FALSE },
  { "i2c", "I2C", SYSTEM_KIND_FLAG, "i2c", PI, TRUE },
  { "spi", "SPI", SYSTEM_KIND_FLAG, "spi", PI, TRUE },
  { "serial", "the serial port", SYSTEM_KIND_SERIAL, NULL, PI, TRUE },
  { "camera", "camera detection", SYSTEM_KIND_FLAG, "camera", PI, TRUE },
  { "ssh", "SSH", SYSTEM_KIND_FLAG, "ssh", PI, FALSE },
  { "vnc", "VNC", SYSTEM_KIND_VNC, "vnc", PI, FALSE },
  { "bootTo", "what the computer starts to", SYSTEM_KIND_BOOT_TO, NULL, PI, FALSE },
  { "autologin", "automatic login", SYSTEM_KIND_AUTOLOGIN, NULL, PI, FALSE },
  { "panelRotation", "the rotation of the built-in screen", SYSTEM_KIND_PANEL, NULL, PI, FALSE },
  { "wifiCountry", "the Wi-Fi country", SYSTEM_KIND_COUNTRY, NULL, PI, FALSE },
};

const SystemSetting *
system_settings (gsize *n)
{
  *n = G_N_ELEMENTS (SETTINGS);
  return SETTINGS;
}

const SystemSetting *
system_setting_find (const char *name)
{
  for (gsize i = 0; i < G_N_ELEMENTS (SETTINGS); i++)
    if (g_str_equal (SETTINGS[i].name, name))
      return &SETTINGS[i];
  return NULL;
}

const GVariantType *
system_setting_type (const SystemSetting *setting)
{
  switch (setting->kind)
    {
    case SYSTEM_KIND_FLAG:
    case SYSTEM_KIND_VNC:
    case SYSTEM_KIND_NETWORK_TIME:
      return G_VARIANT_TYPE_BOOLEAN;
    default:
      return G_VARIANT_TYPE_STRING;
    }
}

char *
system_setting_show (GVariant *value)
{
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN))
    return g_strdup (g_variant_get_boolean (value) ? "on" : "off");
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    {
      const char *text = g_variant_get_string (value, NULL);
      return g_strdup (*text != '\0' ? text : "not set");
    }
  return g_variant_print (value, FALSE);
}

/* Checking ------------------------------------------------------------------- */

static const char *const SERIAL_MODES[] = { "off", "port", "console", NULL };

/* 1 to 63 letters, digits and hyphens, not starting or ending with a
 * hyphen. raspi-config does not check it, and puts it into a sed command. */
static gboolean
hostname_valid (const char *name)
{
  gsize length = strlen (name);
  if (length < 1 || length > 63 || name[0] == '-' || name[length - 1] == '-')
    return FALSE;
  for (const char *c = name; *c != '\0'; c++)
    if (!g_ascii_isalnum (*c) && *c != '-')
      return FALSE;
  return TRUE;
}

static gboolean
country_valid (const char *code)
{
  return strlen (code) == 2 && g_ascii_isupper (code[0]) && g_ascii_isupper (code[1]);
}

GVariant *
system_setting_check (const SystemConfig *config, const SystemSetting *setting, GVariant *value, GError **error)
{
  const GVariantType *type = system_setting_type (setting);
  if (!g_variant_is_of_type (value, type))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "%s takes a value of type %s, not %s", setting->name,
                   g_variant_type_peek_string (type), g_variant_get_type_string (value));
      return NULL;
    }
  if (g_variant_type_equal (type, G_VARIANT_TYPE_BOOLEAN))
    return g_variant_ref_sink (value);

  const char *text = g_variant_get_string (value, NULL);
  switch (setting->kind)
    {
    case SYSTEM_KIND_SERIAL:
      if (!g_strv_contains (SERIAL_MODES, text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                       "the serial port is \"off\", \"port\" or \"console\", not '%s'", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_BOOT_TO:
      if (!g_str_equal (text, "desktop") && !g_str_equal (text, "console"))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                       "the computer starts to the \"desktop\" or the \"console\", not '%s'", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_AUTOLOGIN:
      if (*text != '\0' && !system_boot_person (config, text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "'%s' is not a person who can log in", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_PANEL:
      if (!system_panel_rotation_valid (text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                       "the built-in screen is turned by \"0\", \"90\", \"180\" or \"270\" degrees, not '%s'", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_KEYBOARD:
      if (!system_keyboard_valid (config, text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "'%s' is not a keyboard layout", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_COUNTRY:
      {
        g_autofree char *code = g_ascii_strup (text, -1);
        if (!country_valid (code))
          {
            g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                         "a Wi-Fi country is a two-letter ISO 3166 code, not '%s'", text);
            return NULL;
          }
        return g_variant_ref_sink (g_variant_new_string (code));
      }
    case SYSTEM_KIND_HOSTNAME:
      if (!hostname_valid (text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                       "'%s' is not a hostname: use 1 to 63 letters, digits and hyphens, not starting or ending "
                       "with a hyphen", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_TIMEZONE:
      if (!system_timezone_valid (config, text))
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "'%s' is not a time zone", text);
          return NULL;
        }
      break;
    case SYSTEM_KIND_FLAG:
    case SYSTEM_KIND_VNC:
    case SYSTEM_KIND_NETWORK_TIME:
      g_assert_not_reached ();
    }
  return g_variant_ref_sink (value);
}

/* Reading ------------------------------------------------------------------------ */

static gboolean
flag (const SystemConfig *config, const char *name, gboolean *on, GError **error)
{
  g_autofree char *function = g_strconcat ("get_", name, NULL);
  return system_raspi_flag (config, function, on, error);
}

/* "off" (the port off: with a console in cmdline.txt, as on a fresh
 * Raspberry Pi OS, there is no port to log in on), "port" or "console". */
static const char *
read_serial (const SystemConfig *config, GError **error)
{
  gboolean port, console;
  if (!flag (config, "serial_hw", &port, error))
    return NULL;
  if (!port)
    return "off";
  if (!flag (config, "serial_cons", &console, error))
    return NULL;
  return console ? "console" : "port";
}

/* The code, or "" when none is set: get_wifi_country then prints nothing
 * and ends with 1. */
static char *
read_country (const SystemConfig *config, GError **error)
{
  const char *const args[] = { "get_wifi_country", NULL };
  int status;
  g_autofree char *out = NULL;
  if (!system_raspi_run (config, NULL, args, &status, &out, error))
    return NULL;
  g_strstrip (out);
  if (status == 1 && *out == '\0')
    return g_strdup ("");
  if (status != 0)
    {
      g_autofree char *message = system_raspi_failure (args, status, out);
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, message);
      return NULL;
    }
  return g_steal_pointer (&out);
}

static char *
read_hostname (const SystemConfig *config, GError **error)
{
  g_autofree char *out = NULL;
  if (!system_raspi_run (config, NULL, (const char * const[]) { "get_hostname", NULL }, NULL, &out, error))
    return NULL;
  return g_strdup (g_strstrip (out));
}

GVariant *
system_setting_read (const SystemConfig *config, const SystemSetting *setting, GError **error)
{
  GVariant *value = NULL;
  switch (setting->kind)
    {
    case SYSTEM_KIND_FLAG:
    case SYSTEM_KIND_VNC:
      {
        gboolean on;
        if (flag (config, setting->function, &on, error))
          value = g_variant_new_boolean (on);
        break;
      }
    case SYSTEM_KIND_SERIAL:
      {
        const char *mode = read_serial (config, error);
        if (mode != NULL)
          value = g_variant_new_string (mode);
        break;
      }
    case SYSTEM_KIND_BOOT_TO:
      {
        const char *to = system_boot_read_to (config, error);
        if (to != NULL)
          value = g_variant_new_string (to);
        break;
      }
    case SYSTEM_KIND_AUTOLOGIN:
      value = g_variant_new_take_string (system_boot_read_autologin (config));
      break;
    case SYSTEM_KIND_PANEL:
      {
        char *rotation = system_panel_read_rotation (config, error);
        if (rotation != NULL)
          value = g_variant_new_take_string (rotation);
        break;
      }
    case SYSTEM_KIND_KEYBOARD:
      {
        char *layout = system_keyboard_read (config, error);
        if (layout != NULL)
          value = g_variant_new_take_string (layout);
        break;
      }
    case SYSTEM_KIND_COUNTRY:
      {
        char *code = read_country (config, error);
        if (code != NULL)
          value = g_variant_new_take_string (code);
        break;
      }
    case SYSTEM_KIND_HOSTNAME:
      {
        char *name = read_hostname (config, error);
        if (name != NULL)
          value = g_variant_new_take_string (name);
        break;
      }
    case SYSTEM_KIND_TIMEZONE:
      value = g_variant_new_take_string (system_timezone_read (config));
      break;
    case SYSTEM_KIND_NETWORK_TIME:
      {
        gboolean on;
        if (system_clock_read_network (config, &on, error))
          value = g_variant_new_boolean (on);
        break;
      }
    }
  return value != NULL ? g_variant_ref_sink (value) : NULL;
}

/* Changing ------------------------------------------------------------------------- */

static gboolean
run_do (const SystemConfig *config, const SystemCaller *caller, const char *function, const char *value,
        GError **error)
{
  const char *const args[] = { function, value, NULL };
  return system_raspi_run (config, caller, args, NULL, NULL, error);
}

static gboolean
set_flag (const SystemConfig *config, const SystemCaller *caller, const char *name, gboolean on, GError **error)
{
  g_autofree char *function = g_strconcat ("do_", name, NULL);
  return run_do (config, caller, function, on ? "0" : "1", error);
}

static gboolean
change (const SystemConfig *config, const SystemCaller *caller, const SystemSetting *setting, GVariant *value,
        GError **error)
{
  switch (setting->kind)
    {
    case SYSTEM_KIND_VNC:
      /* raspi-config turns wayvnc on under labwc, but does not install it:
       * without it, it fails and does not say why. */
      if (g_variant_get_boolean (value) && !g_file_test (config->wayvnc, G_FILE_TEST_EXISTS))
        {
          g_autoptr (GError) failed = NULL;
          if (!system_raspi_install (config, "wayvnc", &failed))
            {
              g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED,
                           "VNC needs the package wayvnc, which could not be installed: %s", failed->message);
              return FALSE;
            }
        }
      return set_flag (config, caller, setting->function, g_variant_get_boolean (value), error);
    case SYSTEM_KIND_FLAG:
      return set_flag (config, caller, setting->function, g_variant_get_boolean (value), error);
    case SYSTEM_KIND_BOOT_TO:
      return system_boot_set_to (config, g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_AUTOLOGIN:
      return system_boot_set_autologin (config, g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_PANEL:
      return system_panel_set_rotation (config, g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_KEYBOARD:
      return system_keyboard_set (config, g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_SERIAL:
      {
        /* As raspi-config's own menu does: the console first, then the
         * port. */
        const char *mode = g_variant_get_string (value, NULL);
        gboolean want_console = g_str_equal (mode, "console"), want_port = !g_str_equal (mode, "off");
        gboolean console, port;
        if (!flag (config, "serial_cons", &console, error))
          return FALSE;
        if (console != want_console && !set_flag (config, caller, "serial_cons", want_console, error))
          return FALSE;
        if (!flag (config, "serial_hw", &port, error))
          return FALSE;
        if (port != want_port && !set_flag (config, caller, "serial_hw", want_port, error))
          return FALSE;
        return TRUE;
      }
    case SYSTEM_KIND_COUNTRY:
      {
        const char *code = g_variant_get_string (value, NULL);
        g_autoptr (GError) failed = NULL;
        if (run_do (config, caller, "do_wifi_country", code, &failed))
          return TRUE;
        g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "raspi-config did not take %s as a Wi-Fi country: %s",
                     code, failed->message);
        return FALSE;
      }
    case SYSTEM_KIND_HOSTNAME:
      return run_do (config, caller, "do_hostname", g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_TIMEZONE:
      return run_do (config, caller, "do_change_timezone", g_variant_get_string (value, NULL), error);
    case SYSTEM_KIND_NETWORK_TIME:
      return system_clock_set_network (config, g_variant_get_boolean (value), error);
    }
  g_assert_not_reached ();
}

gboolean
system_setting_write (const SystemConfig *config, const SystemCaller *caller, const SystemSetting *setting,
                      GVariant *value, GVariant **before, GVariant **after, GError **error)
{
  g_autoptr (GVariant) was = system_setting_read (config, setting, error);
  if (was == NULL)
    return FALSE;
  g_autoptr (GVariant) now = NULL;
  if (g_variant_equal (was, value))
    now = g_variant_ref (was);
  else if (!change (config, caller, setting, value, error)
           || (now = system_setting_read (config, setting, error)) == NULL)
    return FALSE;

  if (!g_variant_equal (now, value))
    {
      g_autofree char *shown = system_setting_show (now);
      if (setting->kind == SYSTEM_KIND_HOSTNAME || setting->kind == SYSTEM_KIND_TIMEZONE)
        g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "raspi-config ran, but %s is '%s'", setting->label,
                     shown);
      else
        g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s, but %s is %s%s",
                     setting->kind == SYSTEM_KIND_NETWORK_TIME ? "systemd-timedated answered"
                     : setting->kind == SYSTEM_KIND_BOOT_TO    ? "systemd answered"
                     : setting->kind == SYSTEM_KIND_PANEL      ? "the startup file was changed"
                     : setting->kind == SYSTEM_KIND_KEYBOARD   ? "the keyboard's file was changed"
                                                               : "raspi-config ran",
                     setting->label, g_variant_equal (now, was) ? "still " : "", shown);
      return FALSE;
    }
  if (before != NULL)
    *before = g_steal_pointer (&was);
  if (after != NULL)
    *after = g_steal_pointer (&now);
  return TRUE;
}
