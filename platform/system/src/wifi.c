/* The one file here that opens a network socket: to send a ping, never to
 * listen (build/security/exceptions.txt). */

#include "wifi.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <linux/route.h>
#include <netinet/ip_icmp.h>

/* Wi-Fi devices belong to a radio, which the kernel links to them. */
static bool
is_wifi (const char *devices, const char *device)
{
  if (strchr (device, '/') != NULL)
    return false;
  char path[PATH_MAX];
  int length = snprintf (path, sizeof path, "%s/%s/phy80211", devices, device);
  return length > 0 && (size_t) length < sizeof path && access (path, F_OK) == 0;
}

static bool
is_known (const WifiRouter *found, size_t n, const char *device, in_addr_t address)
{
  for (size_t i = 0; i < n; i++)
    if (found[i].address.s_addr == address && strcmp (found[i].device, device) == 0)
      return true;
  return false;
}

size_t
wifi_routers (const char *routes, const char *devices, WifiRouter found[WIFI_ROUTERS])
{
  FILE *table = fopen (routes, "re");
  if (table == NULL)
    return 0;
  size_t n = 0;
  char line[512];
  /* The first line names the columns. Addresses are hexadecimal, as the
   * machine holds them in network order. */
  bool header = true;
  while (n < WIFI_ROUTERS && fgets (line, sizeof line, table) != NULL)
    {
      char device[IFNAMSIZ];
      unsigned int destination, address, flags, mask;
      if (header)
        {
          header = false;
          continue;
        }
      if (sscanf (line, "%15s %8x %8x %4x %*s %*s %*s %8x", device, &destination, &address, &flags, &mask) != 5)
        continue;
      if (destination != 0 || mask != 0 || address == 0 || (flags & (RTF_UP | RTF_GATEWAY)) != (RTF_UP | RTF_GATEWAY))
        continue;
      if (!is_wifi (devices, device) || is_known (found, n, device, address))
        continue;
      strcpy (found[n].device, device);
      found[n].address.s_addr = address;
      n++;
    }
  fclose (table);
  return n;
}

void
wifi_address (const WifiRouter *router, char text[WIFI_ADDRESS_LENGTH])
{
  inet_ntop (AF_INET, &router->address, text, WIFI_ADDRESS_LENGTH);
}

bool
wifi_ping (const WifiRouter *router, uint16_t number)
{
  /* A socket for each: the answers go with it, unread. */
  int fd = socket (AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, IPPROTO_ICMP);
  if (fd < 0)
    return false;
  /* The kernel fills in the checksum and the identifier. */
  struct icmphdr request = { .type = ICMP_ECHO, .un.echo.sequence = htons (number) };
  struct sockaddr_in to = { .sin_family = AF_INET, .sin_addr = router->address };
  bool sent = setsockopt (fd, SOL_SOCKET, SO_BINDTODEVICE, router->device,
                          (socklen_t) strlen (router->device)) == 0
              && sendto (fd, &request, sizeof request, MSG_DONTROUTE, (struct sockaddr *) &to, sizeof to)
                   == (ssize_t) sizeof request;
  int error = errno;
  close (fd);
  errno = error;
  return sent;
}
