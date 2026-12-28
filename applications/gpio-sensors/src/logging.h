// GPIO & Sensors logs to the category mfruit.gpio: warnings always; what it
// and the helper tell each other at debug level, which QT_LOGGING_RULES turns
// on ("mfruit.gpio.debug=true").
#pragma once

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcGpio)
