// mFruit Store logs to the category mfruit.store: warnings always; what it
// finds and does at debug level, which QT_LOGGING_RULES turns on
// ("mfruit.store.debug=true"), as the tests do.
#pragma once

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcStore)
