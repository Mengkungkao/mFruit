// What DisplayServer decides without the compositor: which resolutions,
// refresh rates, scales and rotations to offer for a screen, what a screen
// is called, where the others go when one changes size, how several screens
// work together, and the profiles that kanshi puts the settings back from.
#pragma once

#include <QList>
#include <QPoint>
#include <QSize>
#include <QString>
#include <optional>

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
    // Made by the compositor, with nothing to see it on.
    bool isVirtual = false;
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
// The same among the others. While they show the same picture there are only
// the sizes they share, and turning over; a size or a scale is for all.
QList<Choice> choices(const QList<Screen> &screens, const Screen &screen, Setting setting);
QList<Screen> change(const QList<Screen> &screens, const QString &name, Setting setting, const QString &value);
// Every screen, with this one in place of the one on the same plug, and
// those to its right and under it moved so that they still touch.
QList<Screen> arrange(const QList<Screen> &screens, const Screen &screen);
// The screen may not be readable after this change: the person has to say
// that it is.
bool needsAnswer(const Screen &before, const Screen &after);

// Those that count: a virtual one does only when there is no other. labwc can
// make one of its own when no screen is on, and takes it away again.
QList<Screen> thatCount(const QList<Screen> &screens);

// A panel of the computer's own, such as the Whisplay HAT Plus: on a plug that
// nobody pulls out.
bool isBuiltIn(const Screen &screen);
// A port that says nothing of what is plugged in, and may have nothing in it:
// cmdline.txt can force an HDMI port on.
bool isSilentPort(const Screen &screen);

// What it takes of the desktop.
QSize size(const Screen &screen);
// What to call it, among the others.
QString title(const Screen &screen, const QList<Screen> &screens);

// Several screens: a desktop across all of them ("extend"), the same picture
// on all ("duplicate"), or one of them alone ("only:" and its plug).
struct Arrangement {
    QString value;
    // "Extend", "Duplicate", "ARZOPA Only".
    QString text;
    // Why it is not possible, or "".
    QString detail;
    bool current = false;
    bool possible = true;

    bool operator==(const Arrangement &other) const = default;
};

// The one in use; "" with a single screen, or when it is none of them.
QString together(const QList<Screen> &screens);
// What there is to choose from: nothing with a single screen.
QList<Arrangement> arrangements(const QList<Screen> &screens);
// The screens as they are for one of those; as they were if it is not
// possible. main is the plug of the main screen, and file is displays.conf,
// which knows each screen's own settings and the last extended desktop.
QList<Screen> arranged(const QList<Screen> &screens, const QString &arrangement, const QString &main,
                       const QString &file);

// The screens in the places that the file has for them; nothing if it has
// none for this set of screens, or if more than their places differs.
std::optional<QList<Screen>> savedPlaces(const QList<Screen> &screens, const QString &file);

// Every screen turned on: side by side, or as they last were.
QList<Screen> allOn(const QList<Screen> &screens, const QString &file);

// Where a screen stands, seen from the others.
enum class Side { Left, Right, Above, Below };
// The screens with this one let go of at a place in the desktop: beside the
// closest of the others, touching it and covering none. Nothing is left of 0
// or above it, so the others may move over.
QList<Screen> placed(const QList<Screen> &screens, const QString &name, const QPoint &place);
// The same, on that side of the first of the others.
QList<Screen> beside(const QList<Screen> &screens, const QString &name, Side side);

// The plug of the main screen: the one that chosen names, or the first that
// is on; "" when none is.
QString mainScreen(const QList<Screen> &screens, const QString &chosen);
// What to write down for the screen on this plug to be the main one.
QString mainText(const QList<Screen> &screens, const QString &name);

// ~/.config/mfruitos/displays.conf, which kanshi reads, for this set of
// screens as they are now, and as they were before a change. kanshi takes the
// first profile that has just the screens that are connected, so the one in
// use is the first. After it comes what is only remembered: the last extended
// desktop, and each screen alone, which is also what turns one on when the
// only one in use is unplugged. The profiles of other screens stay.
//
// How a built-in panel is turned goes for every set of screens that it is in,
// and the last profiles are for it with any others. A silent port beside it
// makes no set of its own.
QString withProfile(const QString &file, const QList<Screen> &screens, const QList<Screen> &before = {});

} // namespace DisplayLogic
