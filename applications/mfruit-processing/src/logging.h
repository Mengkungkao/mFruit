// Processing logs to the category mfruit.processing: warnings always; what it
// finds and does at debug level, which QT_LOGGING_RULES turns on
// ("mfruit.processing.debug=true"), as the tests do.
#pragma once

#include <QLoggingCategory>

Q_DECLARE_LOGGING_CATEGORY(lcProcessing)
