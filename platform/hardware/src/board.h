/* The computer mFruit OS runs on: what the kernel says it is, and what its
 * folder in hardware/profiles/ says about it. */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* A pin of the board's header. */
typedef struct {
  guint number;     /* on the header, from 1 */
  char *name;       /* "GPIO2", "3V3", "GND" */
  int gpio;         /* 2; -1 for a pin that is no GPIO */
  GStrv functions;  /* what else it is: "SDA" */
} HardwarePin;

typedef struct {
  char *root;         /* put before every path; "" but in tests */
  char *model;        /* "" when the firmware gives none, as on a PC */
  char *profile;      /* the profile's folder, or "" */
  guint64 memory;     /* in bytes, as sold; 0 when not known */
  GPtrArray *header;  /* of HardwarePin, by number */
  GHashTable *buses;  /* "i2c" -> its device nodes (GStrv) */
} HardwareBoard;

/* Reads /proc below root, and the profiles in data/profiles/. It always
 * answers: what is not there, or has no profile, is empty. */
HardwareBoard *hardware_board_new (const char *root, const char *data);
void hardware_board_free (HardwareBoard *board);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (HardwareBoard, hardware_board_free)

/* The nodes of a bus of the header that are there now. */
GStrv hardware_board_nodes (HardwareBoard *board, const char *bus);

/* The kernel has a little less memory than was sold: the size that was, in
 * bytes, by the rule Settings' About page has
 * (desktop/settings/src/computerlogic.cpp). */
guint64 hardware_memory_sold (guint64 kib);

G_END_DECLS
