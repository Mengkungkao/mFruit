// Plain names for the services that mFruit OS has: "Wi-Fi" for
// wpa_supplicant.service. systemd's own descriptions are for people who know
// the programs.
#pragma once

#include <QString>

struct PlainName
{
    QString name;
    // One of the theme's glyphs, or empty.
    QString glyph;
};

// Empty for a unit that is not in the list. personal: of the person's own
// systemd.
PlainName plainName(const QString &unit, bool personal);
