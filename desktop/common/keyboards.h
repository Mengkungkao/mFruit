// Whether a keyboard is connected, for QML: with none, the on-screen keyboard
// of the login screen and the lock screen opens when a field is pressed.
//
//     Keyboards { id: keyboards }
//     ... keyboards.connected
//     ... keyboards.touchScreen
#pragma once

#include <QtQml/qqmlregistration.h>

#include "keyboarddevices.h"

class Keyboards : public KeyboardDevices
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool touchScreen READ touchScreen NOTIFY touchScreenChanged)
    Q_PROPERTY(bool touchpad READ touchpad NOTIFY touchpadChanged)

public:
    using KeyboardDevices::KeyboardDevices;
};
