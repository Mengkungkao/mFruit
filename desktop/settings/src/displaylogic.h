// What the Display page decides without the compositor: which resolutions,
// refresh rates, scales and rotations to offer for a screen, what a screen
// is called, where the others go when one changes size, and the profile that
// kanshi puts the settings back from.
#pragma once

#include <QList>
#include <QSize>
#include <QString>

namespace DisplayLogic {

struct Mode {
    int width = 0;
    int height = 0;
    // In mHz; 0 when the compositor does not say.
    int refresh = 0;
    bool preferred = false;

    bool operator==(const Mode &other) const = default;
};

struct Screen {
    // The plug: "HDMI-A-1".
    QString name;
    // What the screen says of itself; null when it does not.
    QString make;
    QString model;
    QString serial;
    bool enabled = true;
    QList<Mode> modes;
    // The one in use.
    Mode mode;
    // In the desktop's coordinates.
    int x = 0;
    int y = 0;
    // wl_output.transform: 0 to 3 are quarter turns, 4 to 7 flipped ones.
    int transform = 0;
    double scale = 1;

    bool operator==(const Screen &other) const = default;
};

// The settings of a screen that the page has a row for.
enum class Setting { Resolution, Refresh, Scale, Rotation };

struct Choice {
    // What change() takes: "1920x1080", "60000", "1.25", "1".
    QString value;
    QString text;
    // "Recommended", or "".
    QString detail;
    bool current = false;

    bool operator==(const Choice &other) const = default;
};

// What there is to choose from, with the one in use marked.
QList<Choice> choices(const Screen &screen, Setting setting);
// The one in use, in words: "1920 × 1080", "60 Hz", "125%", "90°".
QString text(const Screen &screen, Setting setting);

// The screen with a setting changed to a choice's value; as it was when the
// value is none of the choices. A new resolution keeps the refresh rate
// closest to the one in use, and lowers a scale that is too large for it.
Screen change(const Screen &screen, Setting setting, const QString &value);
// Every screen, with this one in place of the one on the same plug, and
// those to its right and under it moved so that they still touch.
QList<Screen> arrange(const QList<Screen> &screens, const Screen &screen);
// The screen may not be readable after this change: the person has to say
// that it is.
bool needsAnswer(const Screen &before, const Screen &after);

// What it takes of the desktop.
QSize size(const Screen &screen);
// What to call it, among the others.
QString title(const Screen &screen, const QList<Screen> &screens);

// ~/.config/mfruitos/displays.conf, which kanshi reads, with a profile for
// this set of screens in place of the one it had. The other profiles stay.
QString withProfile(const QString &file, const QList<Screen> &screens);

} // namespace DisplayLogic
