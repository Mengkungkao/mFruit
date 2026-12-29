#include "soundlogic.h"

#include <QHash>
#include <QtMath>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace SoundLogic {
namespace {

enum class Kind { Other, BuiltIn, Hdmi, Usb, Bluetooth };

bool has(const QString &text, QStringView word)
{
    return text.contains(word, Qt::CaseInsensitive);
}

Kind kind(const Info &info)
{
    // PipeWire's word for it, or PulseAudio's.
    if (info.api.startsWith(u"bluez"_s))
        return Kind::Bluetooth;
    if (info.api != u"alsa"_s)
        return Kind::Other;
    if (has(info.port, u"hdmi") || has(info.portText, u"hdmi") || has(info.id, u"hdmi") || has(info.card, u"hdmi"))
        return Kind::Hdmi;
    return info.bus == u"usb"_s ? Kind::Usb : Kind::BuiltIn;
}

QString firstOf(std::initializer_list<QString> names)
{
    for (const QString &name : names) {
        if (!name.isEmpty())
            return name;
    }
    return {};
}

// The server calls every card on the board "Built-in Audio": what is plugged
// in says more, and then the card's own name.
QString builtInName(const Info &info, bool input)
{
    const auto plug = [&](QStringView word) { return has(info.port, word) || has(info.portText, word); };
    if (input) {
        if (plug(u"headset"))
            return u"Headset Microphone"_s;
        if (plug(u"mic"))
            return u"Microphone"_s;
        if (plug(u"line"))
            return u"Line In"_s;
    } else {
        if (plug(u"headphone") || plug(u"headset"))
            return u"Headphones"_s;
        if (plug(u"speaker"))
            return u"Speakers"_s;
        if (plug(u"line"))
            return u"Line Out"_s;
        if (has(info.card, u"headphone"))
            return u"Headphones"_s;
    }
    return firstOf({info.card, info.device, info.description, info.id});
}

Choice choice(const Info &info, bool input)
{
    switch (kind(info)) {
    case Kind::Bluetooth:
        return {info.id, firstOf({info.description, info.device, info.id}), u"Bluetooth"_s};
    case Kind::Hdmi:
        if (info.product.isEmpty())
            return {info.id, u"HDMI"_s, {}};
        return {info.id, info.product, u"HDMI"_s};
    case Kind::Usb:
        return {info.id, firstOf({info.device, info.card, info.description, info.id}), u"USB"_s};
    case Kind::BuiltIn:
        return {info.id, builtInName(info, input), u"Built-in"_s};
    case Kind::Other:
        break;
    }
    return {info.id, firstOf({info.description, info.id}), {}};
}

} // namespace

QList<Choice> choices(const QList<Info> &devices, const QString &current, bool input)
{
    QList<Choice> list;
    QHash<QString, int> times;
    for (const Info &info : devices) {
        // The output PipeWire and PulseAudio make up when there is none.
        if (info.id == u"auto_null"_s || (!info.plugged && info.id != current))
            continue;
        Choice next = choice(info, input);
        next.current = info.id == current;
        ++times[next.name];
        list << next;
    }
    // Numbered in the order of their ids, which does not change.
    std::sort(list.begin(), list.end(), [](const Choice &a, const Choice &b) { return a.id < b.id; });
    QHash<QString, int> number;
    for (Choice &next : list) {
        if (times.value(next.name) > 1)
            next.name += u' ' + QString::number(++number[next.name]);
    }
    std::stable_sort(list.begin(), list.end(), [](const Choice &a, const Choice &b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return list;
}

int percent(double volume)
{
    return qRound(volume * 100);
}

} // namespace SoundLogic
