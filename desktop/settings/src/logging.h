// Settings logs to the category mfruit.settings: warnings always; what it
// shows and finds at debug level, which QT_LOGGING_RULES turns on
// ("mfruit.settings.debug=true"), as the tests do.
#pragma once

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcSettings)
