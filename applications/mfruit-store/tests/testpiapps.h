// For the tests: a plugin for Pi-Apps with a small Pi-Apps, in the folder of
// testcatalogue.h. Its script does as the real one, without a script of any
// app's: "Obsidian" installs once release() is called, "Broken" fails, "Asks"
// has its password window put away, "Waits" waits for another installation.
#pragma once

#include <QString>

namespace TestPiApps {

// Installs the plugin, with its apps there or still to be fetched.
void add(bool fetched = true);
void takeAway();
// "installed", "corrupted", or "" for none.
void setStatus(const QString &app, const QString &status);
void setUnfinished(const QString &app);
void release();

} // namespace TestPiApps
