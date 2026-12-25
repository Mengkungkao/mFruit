#include "displaylogic.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <cstdlib>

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
        text += u" enable mode %1x%2"_s.arg(screen.mode.width).arg(screen.mode.height);
        if (screen.mode.refresh > 0)
            text += u'@' + QString::number(screen.mode.refresh / 1000.0, 'f', 3) + u"Hz"_s;
        text += u" position %1,%2 scale %3 transform %4\n"_s.arg(screen.x)
                    .arg(screen.y)
                    .arg(QString::number(screen.scale), transforms.value(screen.transform, transforms.first()));
    }
    return text + u"}\n"_s;
}

// The screens a profile of ours is for.
QSet<QString> screensOf(const QString &profile)
{
    static const QRegularExpression output(uR"(^\s*output\s+(?:"([^"]*)\"|'([^']*)'|(\S+)))"_s,
                                           QRegularExpression::MultilineOption);
    QSet<QString> names;
    for (auto matches = output.globalMatch(profile); matches.hasNext();) {
        const QRegularExpressionMatch match = matches.next();
        names << match.captured(1) + match.captured(2) + match.captured(3);
    }
    return names;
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

QString withProfile(const QString &file, const QList<Screen> &screens)
{
    const QStringList names = identities(screens);
    const QSet<QString> set(names.cbegin(), names.cend());
    // Everything in it but the profile of these screens. A profile ends at a
    // line with nothing but its bracket, as this writes it.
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
            if (screensOf(block) != set)
                others += block;
            block.clear();
            inProfile = false;
        }
    }
    // kanshi takes the first that matches.
    return heading + profile(screens) + others + block;
}

} // namespace DisplayLogic
