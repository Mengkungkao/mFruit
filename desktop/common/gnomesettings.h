// Reading and writing GNOME's settings (GSettings) as text, for DesktopLook,
// AccessChoices, RestChoices and WallClock. The settings are opaque pointers there, so that GLib's
// headers stay out of their headers; include this one first in a .cpp, as
// GLib uses "signals" as a name, which Qt's headers make a keyword.
#pragma once

#include <gio/gio.h>

#include <QString>

#include <initializer_list>

namespace GnomeSettings {

GSettings *gsettings(void *settings);

// The settings of a schema, or null: GSettings ends the program over a schema
// or a key it does not have, so look first.
GSettings *open(const char *schemaId, std::initializer_list<const char *> keys);
bool hasKey(void *settings, const char *key);

// Empty without the key.
QString getString(void *settings, const char *key);
// Whether the person, or a program for them, chose a value: not the default.
bool isChosen(void *settings, const char *key);
// False, with nothing changed, when the key does not take the text.
bool setString(void *settings, const char *key, const QString &text);

// The same for a key that is no text; otherwise is what there is without it.
bool getBool(void *settings, const char *key, bool otherwise);
int getInt(void *settings, const char *key, int otherwise);
uint getUInt(void *settings, const char *key, uint otherwise);
double getDouble(void *settings, const char *key, double otherwise);
bool setBool(void *settings, const char *key, bool on);
bool setInt(void *settings, const char *key, int number);
bool setUInt(void *settings, const char *key, uint number);
bool setDouble(void *settings, const char *key, double number);

} // namespace GnomeSettings
