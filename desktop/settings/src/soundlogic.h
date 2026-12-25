// What the Sound page decides without the sound server: which outputs and
// inputs to offer, and names for them that a person knows.
#pragma once

#include <QList>
#include <QMetaType>
#include <QString>

namespace SoundLogic {

// What the sound server says of an output or an input.
struct Info {
    // Its name there, such as "alsa_output.platform-fe00b840.mailbox.stereo-fallback".
    QString id;
    QString description;
    // Its sound card: what the server calls it ("Built-in Audio"), and its
    // own name ("bcm2835 Headphones").
    QString device;
    QString card;
    // The plug in use: "hdmi-output-0", "HDMI / DisplayPort".
    QString port;
    QString portText;
    // The screen there, by its own name.
    QString product;
    // "alsa", "bluez5"; "usb".
    QString api;
    QString bus;
    // Something is plugged in, or the server cannot tell.
    bool plugged = true;
    // 1 is 100%.
    double volume = 0;
    bool muted = false;
    int channels = 2;

    bool operator==(const Info &other) const = default;
};

// An output or input to choose.
struct Choice {
    QString id;
    QString name;
    // What kind it is, or "".
    QString detail;
    bool current = false;

    bool operator==(const Choice &other) const = default;
};

// The ones to offer, by name, with the one in use (current, an id) marked:
// not the output that the server makes up when there is none, nor one that
// nothing is plugged in to, unless it is in use.
QList<Choice> choices(const QList<Info> &devices, const QString &current, bool input);

int percent(double volume);

} // namespace SoundLogic

Q_DECLARE_METATYPE(SoundLogic::Info)
