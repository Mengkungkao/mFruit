#include "displaylogic.h"

#include <QPoint>
#include <QRect>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

using namespace Qt::StringLiterals;

namespace DisplayLogic {
namespace {

// What the desktop needs to draw on, whichever way the screen is turned.
constexpr int longestSide = 800;
constexpr int shortestSide = 480;
// The smallest resolution offered.
constexpr int smallestWidth = 640;
constexpr int smallestHeight = 480;

// wl_output.transform's values, as kanshi writes them.
const QStringList transforms = {u"normal"_s,  u"90"_s,         u"180"_s,         u"270"_s,
                                u"flipped"_s, u"flipped-90"_s, u"flipped-180"_s, u"flipped-270"_s};

// The top of the file.
const QString heading = u"# The screens as they were set in Settings, for kanshi: see kanshi(5).\n"
                        "# Settings writes a profile here for each set of screens, and\n"
                        "# mfruitos-displays.service puts it back at login.\n"_s;

QString sizeText(const Mode &mode)
{
    return u"%1 × %2"_s.arg(mode.width).arg(mode.height);
}

QString sizeValue(const Mode &mode)
{
    return u"%1x%2"_s.arg(mode.width).arg(mode.height);
}

QString refreshText(int refresh)
{
    // 59.94, but 60 for 60.00; "g" leaves the zeros out.
    return refresh > 0 ? QString::number(std::round(refresh / 10.0) / 100.0, 'g', 6) + u" Hz"_s : u"Automatic"_s;
}

QString scaleText(double scale)
{
    return QString::number(std::lround(scale * 100)) + u'%';
}

bool sameSize(const Mode &a, const Mode &b)
{
    return a.width == b.width && a.height == b.height;
}

// What the screen reports, and the one in use if it does not report that.
QList<Mode> modes(const Screen &screen)
{
    QList<Mode> list = screen.modes;
    const bool known = std::any_of(list.cbegin(), list.cend(), [&](const Mode &mode) {
        return sameSize(mode, screen.mode) && mode.refresh == screen.mode.refresh;
    });
    if (!known && screen.mode.width > 0)
        list << screen.mode;
    return list;
}

bool fits(const Mode &mode, double scale)
{
    const double width = mode.width / scale;
    const double height = mode.height / scale;
    return std::max(width, height) >= longestSide && std::min(width, height) >= shortestSide;
}

QList<double> scales(const Mode &mode)
{
    QList<double> list = {1};
    for (const double scale : {1.25, 1.5, 1.75, 2.0, 2.5, 3.0}) {
        if (fits(mode, scale))
            list << scale;
    }
    return list;
}

QList<Choice> resolutions(const Screen &screen)
{
    QList<Mode> list;
    for (const Mode &mode : modes(screen)) {
        const bool current = sameSize(mode, screen.mode);
        if (!current && (mode.width < smallestWidth || mode.height < smallestHeight))
            continue;
        const auto same = std::find_if(list.begin(), list.end(), [&](const Mode &m) { return sameSize(m, mode); });
        if (same == list.end())
            list << mode;
        else
            same->preferred = same->preferred || mode.preferred;
    }
    std::stable_sort(list.begin(), list.end(), [](const Mode &a, const Mode &b) {
        const qint64 areaA = qint64(a.width) * a.height;
        const qint64 areaB = qint64(b.width) * b.height;
        return areaA != areaB ? areaA > areaB : a.width > b.width;
    });
    QList<Choice> choices;
    for (const Mode &mode : std::as_const(list))
        choices << Choice{sizeValue(mode), sizeText(mode), mode.preferred ? u"Recommended"_s : QString(),
                          sameSize(mode, screen.mode)};
    return choices;
}

QList<Choice> refreshRates(const Screen &screen)
{
    QList<Mode> list;
    for (const Mode &mode : modes(screen)) {
        if (sameSize(mode, screen.mode))
            list << mode;
    }
    std::stable_sort(list.begin(), list.end(), [](const Mode &a, const Mode &b) { return a.refresh > b.refresh; });
    QList<Choice> choices;
    for (const Mode &mode : std::as_const(list)) {
        const Choice choice{QString::number(mode.refresh), refreshText(mode.refresh), {},
                            mode.refresh == screen.mode.refresh};
        // Of two that read the same, the one in use.
        if (!choices.isEmpty() && choices.last().text == choice.text) {
            if (choice.current)
                choices.last() = choice;
        } else {
            choices << choice;
        }
    }
    return choices;
}

QList<Choice> scaleChoices(const Screen &screen)
{
    QList<double> list = scales(screen.mode);
    if (!list.contains(screen.scale)) {
        list << screen.scale;
        std::sort(list.begin(), list.end());
    }
    QList<Choice> choices;
    for (const double scale : std::as_const(list))
        choices << Choice{QString::number(scale), scaleText(scale), {}, scale == screen.scale};
    return choices;
}

QList<Choice> rotations(const Screen &screen)
{
    QList<Choice> choices;
    for (int turn = 0; turn < 4; ++turn)
        choices << Choice{QString::number(turn), turn == 0 ? u"Standard"_s : u"%1°"_s.arg(turn * 90), {},
                          screen.transform == turn};
    return choices;
}

// "HDMI-A-1" is the first HDMI port.
QString plug(const Screen &screen)
{
    QString name = screen.name;
    if (name.startsWith(u"HDMI-A-"_s))
        name.remove(4, 2);
    return name.replace(u'-', u' ');
}

QString ownName(const Screen &screen)
{
    // wlroots gives the number of a model that has no name.
    static const QRegularExpression number(u"^0x[0-9A-Fa-f]+$"_s);
    const QString model = screen.model.trimmed();
    return model.isEmpty() || number.match(model).hasMatch() ? plug(screen) : model;
}

// As kanshi knows the screen: "make model serial", with its own word for
// what the screen does not say; or "" if it says nothing, or something that
// kanshi's file cannot hold.
QString identity(const Screen &screen)
{
    if (screen.make.isEmpty() && screen.model.isEmpty())
        return {};
    const auto said = [](const QString &text) { return text.isNull() ? u"Unknown"_s : text; };
    const QString all = said(screen.make) + u' ' + said(screen.model) + u' ' + said(screen.serial);
    const bool odd = std::any_of(all.cbegin(), all.cend(), [](QChar c) { return c.unicode() < 0x20; });
    if (odd || all.size() > 200 || (all.contains(u'"') && all.contains(u'\'')))
        return {};
    return all;
}

// What the profile calls each screen, in order.
QStringList identities(const QList<Screen> &screens)
{
    QStringList all;
    for (const Screen &screen : screens)
        all << identity(screen);
    QStringList names;
    for (qsizetype i = 0; i < screens.size(); ++i)
        names << (all[i].isEmpty() || all.count(all[i]) > 1 ? screens[i].name : all[i]);
    return names;
}

QString quoted(const QString &name)
{
    const QChar quote = name.contains(u'"') ? u'\'' : u'"';
    return quote + name + quote;
}

QString profile(const QList<Screen> &screens)
{
    const QStringList names = identities(screens);
    QString text = u"profile {\n"_s;
    for (qsizetype i = 0; i < screens.size(); ++i) {
        const Screen &screen = screens[i];
        text += u"\toutput "_s + quoted(names[i]);
        if (!screen.enabled) {
            text += u" disable\n"_s;
            continue;
        }
        text += u" enable"_s;
        // With no mode kanshi leaves it to the compositor.
        if (screen.mode.width > 0)
            text += u" mode %1x%2"_s.arg(screen.mode.width).arg(screen.mode.height);
        if (screen.mode.width > 0 && screen.mode.refresh > 0)
            text += u'@' + QString::number(screen.mode.refresh / 1000.0, 'f', 3) + u"Hz"_s;
        text += u" position %1,%2 scale %3 transform %4\n"_s.arg(screen.x)
                    .arg(screen.y)
                    .arg(QString::number(screen.scale), transforms.value(screen.transform, transforms.first()));
    }
    return text + u"}\n"_s;
}

// What a line of a profile says of a screen: its name is the profile's.
QList<Screen> readProfile(const QString &profile)
{
    static const QRegularExpression output(uR"(^\s*output\s+(?:"([^"]*)\"|'([^']*)'|(\S+))(.*)$)"_s,
                                           QRegularExpression::MultilineOption);
    static const QRegularExpression mode(uR"(\bmode\s+(\d+)x(\d+)(?:@([\d.]+)Hz)?)"_s);
    static const QRegularExpression position(uR"(\bposition\s+(-?\d+),(-?\d+))"_s);
    static const QRegularExpression scale(uR"(\bscale\s+([\d.]+))"_s);
    static const QRegularExpression transform(uR"(\btransform\s+(\S+))"_s);
    QList<Screen> screens;
    for (auto lines = output.globalMatch(profile); lines.hasNext();) {
        const QRegularExpressionMatch line = lines.next();
        const QString settings = line.captured(4);
        Screen screen;
        screen.name = line.captured(1) + line.captured(2) + line.captured(3);
        screen.enabled = !settings.trimmed().startsWith(u"disable"_s);
        if (const auto said = mode.match(settings); said.hasMatch()) {
            screen.mode.width = said.captured(1).toInt();
            screen.mode.height = said.captured(2).toInt();
            screen.mode.refresh = int(std::lround(said.captured(3).toDouble() * 1000));
        }
        if (const auto said = position.match(settings); said.hasMatch()) {
            screen.x = said.captured(1).toInt();
            screen.y = said.captured(2).toInt();
        }
        if (const auto said = scale.match(settings); said.hasMatch() && said.captured(1).toDouble() > 0)
            screen.scale = said.captured(1).toDouble();
        if (const auto said = transform.match(settings); said.hasMatch())
            screen.transform = int(std::max(qsizetype(0), transforms.indexOf(said.captured(1))));
        screens << screen;
    }
    return screens;
}

QSet<QString> namesOf(const QList<Screen> &screens)
{
    QSet<QString> names;
    for (const Screen &screen : screens)
        names << screen.name;
    return names;
}

// displays.conf in pieces: a profile each, or what stands between them. A
// profile ends at a line with nothing but its bracket, as this writes it.
struct Piece {
    QString text;
    // What it says of its screens; none for what is not a profile.
    QList<Screen> screens;
};

QList<Piece> pieces(const QString &file)
{
    QList<Piece> list;
    QString others;
    QString block;
    bool inProfile = false;
    QStringList lines = (file.startsWith(heading) ? file.mid(heading.size()) : file).split(u'\n');
    if (lines.last().isEmpty())
        lines.removeLast();
    for (const QString &line : std::as_const(lines)) {
        inProfile = inProfile || line.trimmed().startsWith(u"profile"_s);
        (inProfile ? block : others) += line + u'\n';
        if (inProfile && line.trimmed() == u"}"_s) {
            if (!others.isEmpty())
                list << Piece{std::exchange(others, {}), {}};
            const QList<Screen> screens = readProfile(block);
            list << Piece{std::exchange(block, {}), screens};
            inProfile = false;
        }
    }
    // One without an end is left as it is.
    if (!others.isEmpty() || !block.isEmpty())
        list << Piece{others + block, {}};
    return list;
}

bool sameMode(const Mode &a, const Mode &b)
{
    return sameSize(a, b) && a.refresh == b.refresh;
}

qint64 area(const QSize &size)
{
    return qint64(size.width()) * size.height();
}

QSize sizeOf(const Mode &mode)
{
    return {mode.width, mode.height};
}

// The mode the screen is made for, or its largest; none if it reports none.
Mode preferredMode(const Screen &screen)
{
    Mode best;
    for (const Mode &mode : screen.modes) {
        if (mode.preferred)
            return mode;
        if (area(sizeOf(mode)) > area(sizeOf(best)))
            best = mode;
    }
    return best;
}

// The mode of this size to use: the one in use, or the closest to 60 Hz.
std::optional<Mode> modeOfSize(const Screen &screen, const QSize &size)
{
    if (sizeOf(screen.mode) == size)
        return screen.mode;
    std::optional<Mode> best;
    const auto distance = [](const Mode &mode) { return std::abs(mode.refresh - 60000); };
    for (const Mode &mode : screen.modes) {
        if (sizeOf(mode) == size && (!best || distance(mode) < distance(*best)))
            best = mode;
    }
    return best;
}

QRect rect(const Screen &screen)
{
    return {QPoint(screen.x, screen.y), size(screen)};
}

QList<Screen> thoseOn(const QList<Screen> &screens)
{
    QList<Screen> on;
    std::copy_if(screens.cbegin(), screens.cend(), std::back_inserter(on), [](const Screen &s) { return s.enabled; });
    return on;
}

// The size for the same picture on all: one that they all have and the
// desktop fits. Rather one that a screen is made for, so that it is sharp and
// in proportion on that one, than a larger one.
QSize commonSize(const QList<Screen> &screens)
{
    QSize largest;
    QSize madeFor;
    for (const Mode &mode : modes(screens.first())) {
        const QSize size = sizeOf(mode);
        const bool common = std::all_of(screens.cbegin(), screens.cend(), [&](const Screen &screen) {
            const QList<Mode> its = modes(screen);
            return std::any_of(its.cbegin(), its.cend(), [&](const Mode &m) { return sizeOf(m) == size; });
        });
        if (!common || !fits(mode, 1))
            continue;
        if (area(size) > area(largest))
            largest = size;
        const bool made = std::any_of(screens.cbegin(), screens.cend(), [&](const Screen &screen) {
            const Mode preferred = preferredMode(screen);
            return preferred.preferred && sizeOf(preferred) == size;
        });
        if (made && area(size) > area(madeFor))
            madeFor = size;
    }
    return madeFor.isValid() ? madeFor : largest;
}

// A screen that is on, with its own settings: not those it only has while it
// shows the same as another.
bool hasItsOwn(const Screen &screen, const QList<Screen> &screens)
{
    return screen.enabled && screen.mode.width > 0 && together(screens) != u"duplicate"_s;
}

// The screen, on, with its own settings: those in use, or those the file
// remembers, or the last it had, or what it is made for.
Screen withItsOwn(const Screen &screen, const QList<Screen> &screens, const QList<Piece> &file)
{
    Screen own = screen;
    own.enabled = true;
    if (hasItsOwn(screen, screens))
        return own;
    const QSet<QString> alone{identity(screen).isEmpty() ? screen.name : identity(screen)};
    const auto known = std::find_if(file.cbegin(), file.cend(), [&](const Piece &piece) {
        return namesOf(piece.screens) == alone && piece.screens.first().enabled;
    });
    if (known != file.cend()) {
        const Screen &saved = known->screens.first();
        const auto mode = std::find_if(own.modes.cbegin(), own.modes.cend(),
                                       [&](const Mode &m) { return sameMode(m, saved.mode); });
        if (mode != own.modes.cend())
            own.mode = *mode;
        else if (!own.modes.isEmpty())
            own.mode = preferredMode(own);
        own.scale = saved.scale;
        own.transform = saved.transform;
    } else if (own.mode.width <= 0) {
        own.mode = preferredMode(own);
    }
    if (own.mode.width > 0)
        own.scale = std::min(own.scale, scales(own.mode).last());
    return own;
}

// Nothing left of 0 or above it: X11 apps have trouble there.
QList<Screen> fromTheCorner(QList<Screen> screens)
{
    int left = std::numeric_limits<int>::max();
    int top = left;
    for (const Screen &screen : std::as_const(screens)) {
        if (screen.enabled) {
            left = std::min(left, screen.x);
            top = std::min(top, screen.y);
        }
    }
    for (Screen &screen : screens) {
        if (screen.enabled) {
            screen.x -= left;
            screen.y -= top;
        }
    }
    return screens;
}

// The last extended desktop of these screens that the file remembers: their
// places, and the settings that made them fit.
std::optional<QList<Screen>> lastExtended(const QList<Screen> &screens, const QList<Piece> &file)
{
    const QStringList names = identities(screens);
    for (const Piece &piece : file) {
        if (namesOf(piece.screens) != QSet<QString>(names.cbegin(), names.cend())
            || together(piece.screens) != u"extend"_s || thoseOn(piece.screens).size() != screens.size())
            continue;
        QList<Screen> last = screens;
        for (qsizetype i = 0; i < screens.size(); ++i) {
            const auto saved = std::find_if(piece.screens.cbegin(), piece.screens.cend(),
                                            [&](const Screen &s) { return s.name == names[i]; });
            last[i].enabled = true;
            last[i].mode = saved->mode;
            last[i].scale = saved->scale;
            last[i].transform = saved->transform;
            last[i].x = saved->x;
            last[i].y = saved->y;
        }
        return last;
    }
    return std::nullopt;
}

QList<Screen> extended(const QList<Screen> &screens, const QString &main, const QList<Piece> &file)
{
    QList<Screen> own;
    for (const Screen &screen : screens)
        own << withItsOwn(screen, screens, file);
    if (const auto last = lastExtended(screens, file)) {
        // Where they were, and what has changed since makes room.
        QList<Screen> again = *last;
        for (qsizetype i = 0; i < own.size(); ++i) {
            own[i].x = again[i].x;
            own[i].y = again[i].y;
            again = arrange(again, own[i]);
        }
        return fromTheCorner(again);
    }
    // Side by side, the main one first.
    int right = 0;
    const auto put = [&](Screen &screen) {
        screen.x = right;
        screen.y = 0;
        right += size(screen).width();
    };
    for (Screen &screen : own) {
        if (screen.name == main)
            put(screen);
    }
    for (Screen &screen : own) {
        if (screen.name != main)
            put(screen);
    }
    return own;
}

QList<Screen> duplicated(const QList<Screen> &screens, const QString &main)
{
    const QSize common = commonSize(screens);
    if (!common.isValid())
        return screens;
    const auto first = std::find_if(screens.cbegin(), screens.cend(), [&](const Screen &s) { return s.name == main; });
    // One on its side is not as large as one that is not.
    const bool mixed = std::any_of(screens.cbegin(), screens.cend(), [&](const Screen &s) {
        return s.transform % 2 != screens.first().transform % 2;
    });
    QList<Screen> both = screens;
    for (Screen &screen : both) {
        screen.enabled = true;
        screen.mode = *modeOfSize(screen, common);
        screen.scale = std::min((first == screens.cend() ? screens.first() : *first).scale, scales(screen.mode).last());
        screen.x = 0;
        screen.y = 0;
        if (mixed)
            screen.transform = 0;
    }
    return both;
}

} // namespace

QList<Choice> choices(const Screen &screen, Setting setting)
{
    switch (setting) {
    case Setting::Resolution:
        return resolutions(screen);
    case Setting::Refresh:
        return refreshRates(screen);
    case Setting::Scale:
        return scaleChoices(screen);
    case Setting::Rotation:
        return rotations(screen);
    }
    return {};
}

QString text(const Screen &screen, Setting setting)
{
    switch (setting) {
    case Setting::Resolution:
        return sizeText(screen.mode);
    case Setting::Refresh:
        return refreshText(screen.mode.refresh);
    case Setting::Scale:
        return scaleText(screen.scale);
    case Setting::Rotation:
        return screen.transform < 4 ? rotations(screen).at(screen.transform).text : u"Flipped"_s;
    }
    return {};
}

Screen change(const Screen &screen, Setting setting, const QString &value)
{
    const QList<Choice> offered = choices(screen, setting);
    const auto choice = std::find_if(offered.cbegin(), offered.cend(), [&](const Choice &c) { return c.value == value; });
    if (choice == offered.cend() || choice->current)
        return screen;

    Screen changed = screen;
    switch (setting) {
    case Setting::Resolution: {
        const Mode *best = nullptr;
        const auto distance = [&](const Mode &mode) { return std::abs(mode.refresh - screen.mode.refresh); };
        for (const Mode &mode : screen.modes) {
            if (sizeValue(mode) == value && (best == nullptr || distance(mode) < distance(*best)))
                best = &mode;
        }
        if (best == nullptr)
            return screen;
        changed.mode = *best;
        const QList<double> possible = scales(changed.mode);
        if (changed.scale > possible.last())
            changed.scale = possible.last();
        break;
    }
    case Setting::Refresh:
        for (const Mode &mode : screen.modes) {
            if (sameSize(mode, screen.mode) && mode.refresh == value.toInt())
                changed.mode = mode;
        }
        break;
    case Setting::Scale:
        changed.scale = value.toDouble();
        break;
    case Setting::Rotation:
        changed.transform = value.toInt();
        break;
    }
    return changed;
}

QList<Choice> choices(const QList<Screen> &screens, const Screen &screen, Setting setting)
{
    QList<Choice> list = choices(screen, setting);
    if (together(screens) != u"duplicate"_s)
        return list;
    if (setting == Setting::Rotation) {
        list.removeIf([&](const Choice &choice) { return choice.value.toInt() % 2 != screen.transform % 2; });
    } else if (setting == Setting::Resolution) {
        list.removeIf([&](const Choice &choice) {
            return !std::all_of(screens.cbegin(), screens.cend(), [&](const Screen &other) {
                const QList<Choice> its = choices(other, setting);
                return !other.enabled
                    || std::any_of(its.cbegin(), its.cend(), [&](const Choice &c) { return c.value == choice.value; });
            });
        });
    }
    return list;
}

QList<Screen> change(const QList<Screen> &screens, const QString &name, Setting setting, const QString &value)
{
    const auto screen = std::find_if(screens.cbegin(), screens.cend(),
                                     [&](const Screen &s) { return s.name == name && s.enabled; });
    if (screen == screens.cend())
        return screens;
    const QList<Choice> offered = choices(screens, *screen, setting);
    if (std::none_of(offered.cbegin(), offered.cend(), [&](const Choice &c) { return c.value == value; }))
        return screens;
    const bool all = together(screens) == u"duplicate"_s
        && (setting == Setting::Resolution || setting == Setting::Scale);
    if (!all)
        return arrange(screens, change(*screen, setting, value));
    QList<Screen> changed = screens;
    for (Screen &other : changed) {
        if (other.enabled)
            other = change(other, setting, value);
    }
    return changed;
}

QList<Screen> thatCount(const QList<Screen> &screens)
{
    QList<Screen> real;
    std::copy_if(screens.cbegin(), screens.cend(), std::back_inserter(real), [](const Screen &s) { return !s.isVirtual; });
    return real.isEmpty() ? screens : real;
}

bool isBuiltIn(const Screen &screen)
{
    return !screen.isVirtual
        && (screen.name.startsWith(u"DSI-"_s) || screen.name.startsWith(u"eDP-"_s) || screen.name.startsWith(u"LVDS-"_s));
}

bool isSilentPort(const Screen &screen)
{
    const auto silent = [](const QString &text) { return text.isEmpty() || text == u"Unknown"_s; };
    return !screen.isVirtual && !isBuiltIn(screen) && silent(screen.make) && silent(screen.model);
}

QSize size(const Screen &screen)
{
    QSize size(screen.mode.width, screen.mode.height);
    // The odd ones are on their side.
    if (screen.transform % 2 == 1)
        size.transpose();
    return {int(size.width() / screen.scale), int(size.height() / screen.scale)};
}

QList<Screen> arrange(const QList<Screen> &screens, const Screen &screen)
{
    const auto old = std::find_if(screens.cbegin(), screens.cend(), [&](const Screen &s) { return s.name == screen.name; });
    if (old == screens.cend())
        return screens;
    const QSize before = size(*old);
    const QSize after = size(screen);
    QList<Screen> arranged;
    for (const Screen &other : screens) {
        if (other.name == screen.name) {
            arranged << screen;
            continue;
        }
        Screen moved = other;
        if (other.x >= old->x + before.width())
            moved.x += after.width() - before.width();
        else if (other.y >= old->y + before.height())
            moved.y += after.height() - before.height();
        arranged << moved;
    }
    return arranged;
}

bool needsAnswer(const Screen &before, const Screen &after)
{
    return !sameSize(before.mode, after.mode) || before.mode.refresh != after.mode.refresh
        || before.transform != after.transform;
}

QString title(const Screen &screen, const QList<Screen> &screens)
{
    const QString name = ownName(screen);
    const auto count = std::count_if(screens.cbegin(), screens.cend(),
                                     [&](const Screen &other) { return ownName(other) == name; });
    return count > 1 ? name + u" ("_s + plug(screen) + u')' : name;
}

QString together(const QList<Screen> &screens)
{
    if (screens.size() < 2)
        return {};
    const QList<Screen> on = thoseOn(screens);
    if (on.isEmpty())
        return {};
    if (on.size() == 1)
        return u"only:"_s + on.first().name;
    const QRect first = rect(on.first());
    if (std::all_of(on.cbegin(), on.cend(), [&](const Screen &screen) { return rect(screen) == first; }))
        return u"duplicate"_s;
    for (qsizetype i = 0; i < on.size(); ++i) {
        for (qsizetype j = 0; j < i; ++j) {
            if (rect(on[i]).intersects(rect(on[j])))
                return {};
        }
    }
    return u"extend"_s;
}

QList<Arrangement> arrangements(const QList<Screen> &screens)
{
    if (screens.size() < 2)
        return {};
    const QString current = together(screens);
    const bool common = commonSize(screens).isValid();
    QList<Arrangement> list{
        {u"extend"_s, u"Extend"_s, {}, false, true},
        {u"duplicate"_s, u"Duplicate"_s, common ? QString() : u"These screens have no size in common."_s, false, common}};
    for (const Screen &screen : screens)
        list << Arrangement{u"only:"_s + screen.name, title(screen, screens) + u" Only"_s, {}, false, true};
    for (Arrangement &arrangement : list)
        arrangement.current = arrangement.value == current;
    return list;
}

QList<Screen> arranged(const QList<Screen> &screens, const QString &arrangement, const QString &main,
                       const QString &file)
{
    if (screens.size() < 2 || arrangement == together(screens))
        return screens;
    if (arrangement == u"extend"_s)
        return extended(screens, main, pieces(file));
    if (arrangement == u"duplicate"_s)
        return duplicated(screens, main);
    for (const Screen &screen : screens) {
        if (arrangement != u"only:"_s + screen.name)
            continue;
        QList<Screen> one = screens;
        for (Screen &other : one) {
            other.enabled = other.name == screen.name;
            if (other.enabled) {
                other = withItsOwn(screen, screens, pieces(file));
                other.x = 0;
                other.y = 0;
            }
        }
        return one;
    }
    return screens;
}

std::optional<QList<Screen>> savedPlaces(const QList<Screen> &screens, const QString &file)
{
    const QStringList names = identities(screens);
    const QList<Piece> all = pieces(file);
    // The first is the one that kanshi takes.
    const auto profile = std::find_if(all.cbegin(), all.cend(), [&](const Piece &piece) {
        return !piece.screens.isEmpty() && namesOf(piece.screens) == QSet<QString>(names.cbegin(), names.cend());
    });
    if (profile == all.cend())
        return std::nullopt;
    QList<Screen> places = screens;
    for (qsizetype i = 0; i < screens.size(); ++i) {
        const Screen &saved = *std::find_if(profile->screens.cbegin(), profile->screens.cend(),
                                            [&](const Screen &s) { return s.name == names[i]; });
        Screen &screen = places[i];
        if (saved.enabled != screen.enabled)
            return std::nullopt;
        if (!saved.enabled)
            continue;
        // The compositor counts a scale in 256ths.
        if (!sameMode(saved.mode, screen.mode) || std::abs(saved.scale - screen.scale) > 0.01
            || saved.transform != screen.transform)
            return std::nullopt;
        screen.x = saved.x;
        screen.y = saved.y;
    }
    return places;
}

QList<Screen> allOn(const QList<Screen> &screens, const QString &file)
{
    return extended(screens, mainScreen(screens, {}), pieces(file));
}

QList<Screen> placed(const QList<Screen> &screens, const QString &name, const QPoint &place)
{
    QList<QRect> others;
    qsizetype moved = -1;
    for (qsizetype i = 0; i < screens.size(); ++i) {
        if (screens[i].name == name && screens[i].enabled)
            moved = i;
        else if (screens[i].enabled)
            others << rect(screens[i]);
    }
    if (moved < 0 || others.isEmpty())
        return screens;

    const QSize its = size(screens[moved]);
    // Along a side: in line with the other's start, middle or end when it is
    // close to that, and touching at least a quarter of the shorter one.
    const auto along = [](int wanted, int length, int start, int otherLength) {
        const int shorter = std::min(length, otherLength);
        for (const int line : {start, start + (otherLength - length) / 2, start + otherLength - length}) {
            if (std::abs(wanted - line) <= shorter * 2 / 25)
                return line;
        }
        return std::clamp(wanted, start - length + shorter / 4, start + otherLength - shorter / 4);
    };
    std::optional<QPoint> best;
    const auto distance = [&](const QPoint &point) {
        return std::hypot(double(point.x()) - place.x(), double(point.y()) - place.y());
    };
    for (const QRect &other : std::as_const(others)) {
        const int x = along(place.x(), its.width(), other.x(), other.width());
        const int y = along(place.y(), its.height(), other.y(), other.height());
        for (const QPoint &point : {QPoint(other.x() + other.width(), y), QPoint(other.x() - its.width(), y),
                                    QPoint(x, other.y() + other.height()), QPoint(x, other.y() - its.height())}) {
            const bool covers = std::any_of(others.cbegin(), others.cend(),
                                            [&](const QRect &r) { return r.intersects(QRect(point, its)); });
            if (!covers && (!best || distance(point) < distance(*best)))
                best = point;
        }
    }
    if (!best)
        return screens;
    QList<Screen> list = screens;
    list[moved].x = best->x();
    list[moved].y = best->y();
    return fromTheCorner(list);
}

QList<Screen> beside(const QList<Screen> &screens, const QString &name, Side side)
{
    const auto screen = std::find_if(screens.cbegin(), screens.cend(),
                                     [&](const Screen &s) { return s.name == name && s.enabled; });
    const auto other = std::find_if(screens.cbegin(), screens.cend(),
                                    [&](const Screen &s) { return s.name != name && s.enabled; });
    if (screen == screens.cend() || other == screens.cend())
        return screens;
    const QRect at = rect(*other);
    const QSize its = size(*screen);
    switch (side) {
    case Side::Left:
        return placed(screens, name, {at.x() - its.width(), at.y()});
    case Side::Right:
        return placed(screens, name, {at.x() + at.width(), at.y()});
    case Side::Above:
        return placed(screens, name, {at.x(), at.y() - its.height()});
    case Side::Below:
        return placed(screens, name, {at.x(), at.y() + at.height()});
    }
    return screens;
}

QString mainScreen(const QList<Screen> &screens, const QString &chosen)
{
    const QStringList names = identities(screens);
    const QString wanted = chosen.trimmed();
    QString first;
    for (qsizetype i = 0; i < screens.size(); ++i) {
        if (!screens[i].enabled)
            continue;
        if (!wanted.isEmpty() && (names[i] == wanted || screens[i].name == wanted))
            return screens[i].name;
        if (first.isEmpty() || screens[i].name < first)
            first = screens[i].name;
    }
    return first;
}

QString mainText(const QList<Screen> &screens, const QString &name)
{
    const QStringList names = identities(screens);
    for (qsizetype i = 0; i < screens.size(); ++i) {
        if (screens[i].name == name)
            return names[i] + u'\n';
    }
    return {};
}

namespace {
// The built-in panel with any others, for kanshi, whose "*" is any screen: it
// stays turned beside a monitor that has no profile yet. kanshi takes the
// first profile that fits, so these come last.
QString withAnyOthers(const Screen &panel)
{
    const QString own = u"\toutput "_s + quoted(identities({panel}).first()) + u" enable transform "_s
        + transforms.value(panel.transform, transforms.first()) + u'\n';
    const QString other = u"\toutput \"*\" enable\n"_s;
    return u"profile {\n"_s + own + other + u"}\nprofile {\n"_s + own + other + other + u"}\n"_s;
}

// The profile with the panel turned this way, and the others still beside it.
QString turned(const Piece &piece, const QString &name, int transform)
{
    for (Screen screen : piece.screens) {
        if (screen.name != name || !screen.enabled || screen.transform == transform)
            continue;
        screen.transform = transform;
        return profile(fromTheCorner(arrange(piece.screens, screen)));
    }
    return piece.text;
}
} // namespace

QString withProfile(const QString &file, const QList<Screen> &all, const QList<Screen> &allBefore)
{
    const auto panel = std::find_if(all.cbegin(), all.cend(), [](const Screen &s) { return s.enabled && isBuiltIn(s); });
    const auto thatSay = [&](QList<Screen> list) {
        if (panel != all.cend())
            list.removeIf(isSilentPort);
        return list;
    };
    const QList<Screen> screens = thatSay(all);
    const QList<Screen> before = thatSay(allBefore);
    const QList<Piece> old = pieces(file);
    // Only while it shows its own picture: to show the same as another, the
    // two are turned alike.
    const bool own = panel != all.cend() && hasItsOwn(*panel, all);
    const QString panelName = own ? identities({*panel}).first() : QString();
    const QStringList names = identities(screens);
    const QSet<QString> set(names.cbegin(), names.cend());
    // kanshi takes the first that matches.
    QString text = heading + profile(screens);
    QList<QSet<QString>> written{set};

    if (screens.size() > 1) {
        if (together(screens) != u"extend"_s) {
            // For when Extend is chosen again.
            if (before.size() == screens.size() && together(before) == u"extend"_s
                && thoseOn(before).size() == before.size())
                text += profile(before);
            else if (const auto last = lastExtended(screens, old))
                text += profile(*last);
        }
        for (const Screen &screen : screens) {
            const auto earlier = std::find_if(before.cbegin(), before.cend(),
                                              [&](const Screen &s) { return s.name == screen.name; });
            const bool from = !hasItsOwn(screen, screens) && earlier != before.cend() && hasItsOwn(*earlier, before);
            Screen alone = from ? *earlier : withItsOwn(screen, screens, old);
            alone.x = 0;
            alone.y = 0;
            const QSet<QString> its{identities({alone}).first()};
            // Two of the same say the same.
            if (written.contains(its))
                continue;
            text += profile({alone});
            written << its;
        }
    }
    for (const Piece &piece : old) {
        const QSet<QString> its = namesOf(piece.screens);
        if (own && its == QSet<QString>{panelName, u"*"_s})
            continue;
        if (own && its.contains(panelName) && !written.contains(its) && together(piece.screens) != u"duplicate"_s)
            text += turned(piece, panelName, panel->transform);
        else if (piece.screens.isEmpty() || !written.contains(its))
            text += piece.text;
    }
    return own ? text + withAnyOthers(*panel) : text;
}

} // namespace DisplayLogic
