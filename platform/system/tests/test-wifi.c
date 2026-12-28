/* Which routers are on Wi-Fi, from a table of routes and a folder of devices
 * made for the test. Sending is tested with the program, by
 * tests/test_wifi_keepalive.py. */

#include "helpers.h"
#include "wifi.h"

#include <arpa/inet.h>

#define HEADER "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"

/* The devices: wlan0 and wlan1 are Wi-Fi, eth0 is not. Gives the routers as
 * "device address" words, or "none". */
static char *
routers (const char *table)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *folder = g_dir_make_tmp ("mfruitos-wifi-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree char *routes = g_build_filename (folder, "route", NULL);
  g_autofree char *devices = g_build_filename (folder, "net", NULL);
  for (int i = 0; i < 2; i++)
    {
      g_autofree char *name = g_strdup_printf ("%s/wlan%d/phy80211/name", devices, i);
      write_file (name, "phy0\n");
    }
  g_autofree char *cable = g_build_filename (devices, "eth0", "address", NULL);
  write_file (cable, "88:a2:9e:00:00:01\n");
  if (table != NULL)
    write_file (routes, table);

  WifiRouter found[WIFI_ROUTERS];
  size_t n = wifi_routers (routes, devices, found);
  GString *text = g_string_new (n == 0 ? "none" : NULL);
  for (size_t i = 0; i < n; i++)
    {
      char address[INET_ADDRSTRLEN];
      inet_ntop (AF_INET, &found[i].address, address, sizeof address);
      g_string_append_printf (text, "%s%s %s", i > 0 ? ", " : "", found[i].device, address);
    }
  remove_tree (folder);
  return g_string_free (text, FALSE);
}

static void
check (const char *table, const char *expected)
{
  g_autofree char *found = routers (table);
  g_assert_cmpstr (found, ==, expected);
}

/* As the kernel writes an address: the four bytes in the machine's order. */
static char *
route (const char *device, const char *to, const char *router, const char *flags, int metric)
{
  return g_strdup_printf ("%s\t%08X\t%08X\t%s\t0\t0\t%d\t00000000\t0\t0\t0\n", device, inet_addr (to),
                          inet_addr (router), flags, metric);
}

static void
test_wifi (void)
{
  g_autofree char *home = route ("wlan0", "0.0.0.0", "192.168.0.1", "0003", 600);
  g_autofree char *lan = route ("wlan0", "192.168.0.0", "0.0.0.0", "0001", 600);
  g_autofree char *table = g_strconcat (HEADER, home, lan, NULL);
  check (table, "wlan0 192.168.0.1");
}

static void
test_cable (void)
{
  g_autofree char *cable = route ("eth0", "0.0.0.0", "10.0.0.1", "0003", 100);
  g_autofree char *home = route ("wlan0", "0.0.0.0", "192.168.0.1", "0003", 600);
  g_autofree char *alone = g_strconcat (HEADER, cable, NULL);
  check (alone, "none");
  /* With both, Wi-Fi is kept: it is what is left when the cable goes. */
  g_autofree char *both = g_strconcat (HEADER, cable, home, NULL);
  check (both, "wlan0 192.168.0.1");
}

static void
test_two (void)
{
  g_autofree char *first = route ("wlan0", "0.0.0.0", "192.168.0.1", "0003", 600);
  g_autofree char *again = route ("wlan0", "0.0.0.0", "192.168.0.1", "0003", 700);
  g_autofree char *second = route ("wlan1", "0.0.0.0", "192.168.0.1", "0003", 601);
  g_autofree char *table = g_strconcat (HEADER, first, again, second, NULL);
  check (table, "wlan0 192.168.0.1, wlan1 192.168.0.1");
}

static void
test_not_a_router (void)
{
  /* A route that is down, one to the network itself, one to a host through
   * another, and a default route straight onto the device. */
  g_autofree char *down = route ("wlan0", "0.0.0.0", "192.168.0.1", "0002", 600);
  g_autofree char *host = route ("wlan0", "10.1.2.3", "192.168.0.7", "0007", 600);
  g_autofree char *direct = route ("wlan0", "0.0.0.0", "0.0.0.0", "0001", 600);
  g_autofree char *table = g_strconcat (HEADER, down, host, direct, NULL);
  check (table, "none");
  /* Half of the addresses there are, as VPNs do: not a default route. */
  g_autofree char *half = g_strdup_printf ("%swlan0\t00000000\t%08X\t0003\t0\t0\t50\t%08X\t0\t0\t0\n", HEADER,
                                           inet_addr ("10.8.0.1"), inet_addr ("128.0.0.0"));
  check (half, "none");
}

static void
test_nothing (void)
{
  check (NULL, "none");
  check ("", "none");
  check (HEADER, "none");
  check (HEADER "wlan0\n", "none");
  check (HEADER "wlan0 not a route at all\n", "none");
  g_autofree char *up = route ("../wlan0", "0.0.0.0", "192.168.0.1", "0003", 600);
  g_autofree char *odd = g_strconcat (HEADER, up, NULL);
  check (odd, "none");
}

static void
test_more_than_there_is_room_for (void)
{
  GString *table = g_string_new (HEADER);
  for (int i = 0; i < WIFI_ROUTERS + 3; i++)
    {
      g_autofree char *address = g_strdup_printf ("192.168.%d.1", i);
      g_autofree char *line = route ("wlan0", "0.0.0.0", address, "0003", 600 + i);
      g_string_append (table, line);
    }
  g_autofree char *found = routers (table->str);
  g_assert_true (g_str_has_prefix (found, "wlan0 192.168.0.1, "));
  g_auto (GStrv) words = g_strsplit (found, ", ", -1);
  g_assert_cmpuint (g_strv_length (words), ==, WIFI_ROUTERS);
  g_string_free (table, TRUE);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/wifi/wifi", test_wifi);
  g_test_add_func ("/wifi/cable", test_cable);
  g_test_add_func ("/wifi/two", test_two);
  g_test_add_func ("/wifi/not-a-router", test_not_a_router);
  g_test_add_func ("/wifi/nothing", test_nothing);
  g_test_add_func ("/wifi/more-than-there-is-room-for", test_more_than_there_is_room_for);
  return g_test_run ();
}
