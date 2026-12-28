/* The USB devices with a serial port that are plugged in, from udev, which
 * says when one comes and goes. */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* One serial port of a USB device. */
typedef struct {
  char *port;          /* "/dev/ttyACM0" */
  char *name;          /* to show: one line, never empty */
  char *manufacturer;  /* what the device says itself, as one line; or "" */
  char *product;
  char *serial_number;
  char *vendor_id;     /* "303a" */
  char *product_id;    /* "1001" */
  char *link;          /* "/dev/serial/by-id/...", or "" */
  gboolean usable;     /* whether the person may open the port */
  char *group;         /* the group that may */
  char *device;        /* the USB device: its ports share it, and it has the
                        * same one when it comes back to the same socket */
} HardwarePort;

/* A port came or went. It is freed afterwards if it went. */
typedef void (*HardwarePortFunc) (const HardwarePort *port, gpointer data);

typedef struct HardwareSerial HardwareSerial;

/* The devices there are now, and from now on added() and removed() as they
 * come and go. facts is the folder with usb-serial.conf. */
HardwareSerial *hardware_serial_new (const char *facts, HardwarePortFunc added, HardwarePortFunc removed,
                                     gpointer data);
void hardware_serial_free (HardwareSerial *serial);

/* The ports there are, of HardwarePort, by port. */
GPtrArray *hardware_serial_ports (HardwareSerial *serial);

/* Text from a device as one line: control characters and runs of spaces
 * become one space, and what is longer than most characters ends in "…". */
char *hardware_one_line (const char *text, guint most);

G_END_DECLS
