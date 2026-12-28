# Keeping a quiet Wi-Fi connection

The owner approved this design on 2026-12-28, on the condition that an hour's
trial on the Pi has no drops. It had none: the last line of the table.

## Why

The owner's Raspberry Pi 4 lost its Wi-Fi about every two minutes, for a
moment each time. The Pi's log has `reason=7` for nearly all of the drops: the
router no longer knows the Pi, and the Pi finds out when it next sends
something. On 2026-12-28:

| Time | The Pi | Drops |
|---|---|---|
| 16:50 to 16:59 | quiet | 5 |
| 17:09 to 17:20 | a ping every 10 seconds | 0 |
| 17:21 to 17:29 | quiet | 3 |
| 17:29 to 17:39 | a ping every 45 seconds | 0 |
| 17:40 to 18:02 | quiet | 10 |
| 18:02 to 19:03 | its own ping to the router every 30 seconds | 0 |

Whether the router gives up too soon, or the Pi's Wi-Fi chip does not answer
when the router asks whether it is still there, is not known. The signal was
strong, and power saving was off.

## What it does

While the computer is on Wi-Fi, it sends one ping to the router every 30
seconds. Nothing goes further than the router. On a network cable, with Wi-Fi
off, or while not joined to a network, it sends nothing.

There is no app, no setting and nothing to see.

## Approaches

| | For | Against |
|---|---|---|
| **A small C program as a service** (chosen) | Reads the route each time, so it needs no word from NetworkManager; no rights | One more process, asleep nearly always |
| `ping` started by a NetworkManager dispatcher script | No program | The script runs as root, and has to follow every change of the router and the connection |
| A setting of the Wi-Fi driver or of NetworkManager | Nothing to run | There is none for this in either |
| Keeping the Pi on one band, or band steering off in the router | Nothing to run | The drops are on one band already |

## How

`mfruitos-wifi-keepalive`, in `mfruitos-system`:

- Every 30 seconds it reads the kernel's IPv4 routes (`/proc/net/route`) and
  takes the routers of the default routes over Wi-Fi devices, those with
  `phy80211` in `/sys/class/net/`.
- It sends each one ICMP echo request, on that device, and does not wait for
  the answer. It is the message that has to be sent; whether the router
  answers pings does not matter.
- A message that cannot be sent is left out: the next one follows.
- It runs as a user of its own (`DynamicUser=yes`) without any capability.
  Linux lets anyone ping when `net.ipv4.ping_group_range` says so, which
  Debian's `linux-sysctl-defaults` sets; the package depends on it.

## Left out

- Networks with only IPv6. The home routers this is for all have IPv4.
- A switch in Settings. `systemctl disable --now mfruitos-wifi-keepalive`
  turns it off.
- Finding out whose fault it is. That takes a second Wi-Fi adapter that
  records what is in the air.

## Tests

- Unit tests: which routers it finds, in a table of routes made for the test.
- The program itself, with the loopback device standing for Wi-Fi: the kernel
  counts the pings that arrive.
- In the session test's container: the files, that it is turned on, and that
  systemd takes the unit.
- On the Pi: an hour without a drop, left quiet.
