/* The routers this computer reaches over Wi-Fi, and a message to one. Plain
 * C on Linux, without GLib: mfruitos-wifi-keepalive needs nothing else. */
#pragma once

#include <arpa/inet.h>
#include <net/if.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* More Wi-Fi networks at once than a computer has. */
#define WIFI_ROUTERS 8

typedef struct
{
  char device[IFNAMSIZ];
  struct in_addr address;
} WifiRouter;

/* The routers of the IPv4 default routes over Wi-Fi devices, each once.
 * routes is the kernel's table (/proc/net/route), devices its folder of
 * network devices (/sys/class/net). Gives how many; none when either cannot
 * be read. */
size_t wifi_routers (const char *routes, const char *devices, WifiRouter found[WIFI_ROUTERS]);

/* Its address, for people. */
#define WIFI_ADDRESS_LENGTH INET_ADDRSTRLEN
void wifi_address (const WifiRouter *router, char text[WIFI_ADDRESS_LENGTH]);

/* Sends a router one ping, on its device, and does not wait for the answer:
 * sending is what tells the router that this computer is still there. False,
 * with errno, when it could not be sent. */
bool wifi_ping (const WifiRouter *router, uint16_t number);
