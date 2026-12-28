// The apps of Pi-Apps (https://github.com/Botspot/pi-apps), once its plugin,
// the package mfruitos-store-pi-apps, is installed: read from the copy of
// Pi-Apps that the plugin's script keeps for the person. Installing them is
// PiAppsSoftware's.
#pragma once

#include "appcatalogue.h"

#include <QSet>

namespace PiApps {

// What StoreApp::origin says for them, and what their package begins with:
// "pi-apps:Obsidian". It is no package of the archives.
inline constexpr QLatin1StringView origin("pi-apps");
inline constexpr QLatin1StringView prefix("pi-apps:");

// Whether the plugin is installed; its script; and where that keeps things.
bool there();
QString script();
QString dataFolder();

// Those that run on this computer, by name, without the ones that the plugin
// hides and those that Debian's catalogue has too. Not for the main thread.
QList<StoreApp> read(const QList<StoreApp> &debian);
// Pi-Apps itself, an app like the others, whose package is the plugin.
StoreApp itself();

// The packages, as above, of those that are installed.
QSet<QString> installed();
// Of one, by its name: "installed", "corrupted" (it failed halfway), or
// something else.
QString status(const QString &name);
// It was interrupted while it was installed or removed.
bool unfinished(const QString &name);
// The desktop file that Open starts, or "".
QString desktopId(const QString &name);

// For tests: the plugin's folder, and the script's data; and whether the
// catalogue has Pi-Apps itself.
void setFolders(const QString &plugin, const QString &data);
void setOffered(bool offered);
bool offered();

} // namespace PiApps
