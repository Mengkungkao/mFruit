/* Text from USB devices, which may be anything. The devices themselves are
 * tested by tests/test_hardware.py. */

#include "serial.h"

static void
test_one_line (void)
{
  const struct { const char *text; const char *line; } LINES[] = {
    { NULL, "" },
    { "", "" },
    { " \t\n", "" },
    { "USB JTAG/serial debug unit", "USB JTAG/serial debug unit"  },
    { "  two\n\nlines\x1b[1m ", "two lines [1m" },
    { "bad \xff byte", "bad \xef\xbf\xbd byte" },
    { "1234567890123456", "1234567890123456" },
    { "12345678901234567", "1234567890123456…" },
    { "éééééééééééééééé", "éééééééééééééééé" },
    { "ééééééééééééééé é", "ééééééééééééééé…" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (LINES); i++)
    {
      g_autofree char *line = hardware_one_line (LINES[i].text, i < 6 ? 64 : 16);
      g_assert_cmpstr (line, ==, LINES[i].line);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/serial/one-line", test_one_line);
  return g_test_run ();
}
