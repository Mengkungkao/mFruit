#include "firmware.h"

#include "raspi.h"

#include <string.h>

#define CALL "vcgencmd get_throttled"
#define ANSWER "throttled=0x"

gboolean
system_firmware_throttled (const SystemConfig *config, guint32 *flags, GError **error)
{
  const char *const argv[] = { config->vcgencmd, "get_throttled", NULL };
  int status;
  g_autofree char *out = NULL;
  g_autofree char *errors = NULL;
  if (!system_run (argv, CALL, config->environ, MIN (config->timeout, SYSTEM_FIRMWARE_TIMEOUT), &status, &out,
                   &errors, error))
    return FALSE;
  g_strstrip (out);
  if (status != 0)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, CALL " failed with exit status %d: %s", status,
                   *g_strstrip (errors) != '\0' ? errors : out);
      return FALSE;
    }
  guint64 value;
  if (!g_str_has_prefix (out, ANSWER)
      || !g_ascii_string_to_unsigned (out + strlen (ANSWER), 16, 0, G_MAXUINT32, &value, NULL))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, CALL " printed '%s'", out);
      return FALSE;
    }
  *flags = (guint32) value;
  return TRUE;
}
