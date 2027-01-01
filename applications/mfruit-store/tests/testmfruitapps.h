// For the tests: a stand-in for mfruit-app, in the folder of testcatalogue.h.
// It lists "Maker" (org.mfruitos.Maker), "Guest" (org.example.Guest, by someone
// else) and "Elsewhere", which is for another computer. Installing Maker ends
// once release() is called; Guest cannot be removed.
#pragma once

#include <QString>

namespace TestMFruitApps {

// Puts mfruit-app there. fetched: the catalogue is here already, not only on
// the web.
void add(bool fetched = true);
void takeAway();
// The older version that Maker can go back to, or "" for none.
void setBefore(const QString &version);
// The version of an app that is installed, or "" for none; and the one of
// Maker in the catalogue, 1.0 at first.
void setInstalled(const QString &id, const QString &version);
void setVersion(const QString &version);
// Whether the catalogue on the web takes long.
void setSlow(bool slow);
void release();
// Nothing can be installed, updated or taken back any more.
void setBroken();

} // namespace TestMFruitApps
