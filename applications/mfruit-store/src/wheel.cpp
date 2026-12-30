#include "wheel.h"

#include <QGuiApplication>
#include <QStyleHints>

namespace wheel {

void setUp()
{
    // Flickable goes 24 pixels for each of these lines.
    QGuiApplication::styleHints()->setWheelScrollLines(5);
    // In pixels per second, per second: the only way to say it to Flickable.
    constexpr auto deceleration = "QT_QUICK_FLICKABLE_WHEEL_DECELERATION";
    if (!qEnvironmentVariableIsSet(deceleration))
        qputenv(deceleration, "8000");
}

} // namespace wheel
