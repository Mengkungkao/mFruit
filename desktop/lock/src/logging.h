// The lock screen logs to the category mfruit.lock: what it does and warnings
// always, never what is typed; more at debug level, which QT_LOGGING_RULES
// turns on ("mfruit.lock.debug=true"), as the tests do.
#pragma once

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcLock)
