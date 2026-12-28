/* mfruitos-wifi-keepalive: one ping to the router every 30 seconds while the
 * computer is on Wi-Fi. Some routers forget a computer that has been quiet
 * for a couple of minutes, and its connection is gone until it notices. See
 * platform/system/README.md. */

#include "wifi.h"

#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEFAULT_INTERVAL 30.0
#define LONGEST_INTERVAL 86400.0

static const char *
from_environment (const char *name, const char *otherwise)
{
  const char *value = getenv (name);
  return value != NULL && value[0] != '\0' ? value : otherwise;
}

static bool
read_interval (const char *text, double *seconds)
{
  char *end;
  *seconds = strtod (text, &end);
  return end != text && *end == '\0' && isfinite (*seconds) && *seconds >= 0.01 && *seconds <= LONGEST_INTERVAL;
}

/* Says what changed, once: a connection that is kept writes nothing. */
static void
tell (const WifiRouter *routers, size_t n)
{
  if (n == 0)
    fprintf (stderr, "not on Wi-Fi\n");
  for (size_t i = 0; i < n; i++)
    {
      char address[INET_ADDRSTRLEN];
      inet_ntop (AF_INET, &routers[i].address, address, sizeof address);
      fprintf (stderr, "keeping the connection of %s to %s\n", routers[i].device, address);
    }
}

int
main (int argc, char **argv)
{
  double seconds = DEFAULT_INTERVAL;
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--version") == 0)
        {
          printf ("mfruitos-wifi-keepalive %s\n", SYSTEM_VERSION);
          return 0;
        }
      if (strncmp (argv[i], "--interval=", 11) != 0 || !read_interval (argv[i] + 11, &seconds))
        {
          fprintf (stderr, "usage: mfruitos-wifi-keepalive [--interval=SECONDS] [--version]\n");
          return 2;
        }
    }
  const char *routes = from_environment ("MFRUITOS_WIFI_ROUTES", "/proc/net/route");
  const char *devices = from_environment ("MFRUITOS_WIFI_DEVICES", "/sys/class/net");
  const struct timespec wait = { .tv_sec = (time_t) seconds,
                                 .tv_nsec = (long) ((seconds - (double) (time_t) seconds) * 1e9) };

  /* All of it is compared below, so all of it is set. */
  WifiRouter before[WIFI_ROUTERS] = { 0 };
  size_t n_before = 0;
  for (uint16_t number = 1;; number++)
    {
      WifiRouter now[WIFI_ROUTERS] = { 0 };
      size_t n = wifi_routers (routes, devices, now);
      if (n != n_before || memcmp (now, before, sizeof now) != 0)
        tell (now, n);
      memcpy (before, now, sizeof now);
      n_before = n;
      for (size_t i = 0; i < n; i++)
        /* While Wi-Fi is joining again a message may not go out: the next
         * one follows. Without the right to ping (EACCES), none ever would. */
        if (!wifi_ping (&now[i], number) && errno == EACCES)
          {
            fprintf (stderr, "cannot ping: %s (net.ipv4.ping_group_range)\n", strerror (errno));
            return 1;
          }
      nanosleep (&wait, NULL);
    }
}
