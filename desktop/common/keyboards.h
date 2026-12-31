// Whether a keyboard is connected, for QML: with none, the on-screen keyboard
// of the login screen and the lock screen opens when a field is pressed.
//
//     Keyboards { id: keyboards }
//     ... keyboards.connected
#pragma once

#include <QtQml/qqmlregistration.h>

#include "keyboarddevices.h"

class Keyboards : public KeyboardDevices
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    using KeyboardDevices::KeyboardDevices;
};
