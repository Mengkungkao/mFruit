// Numbers as people read them.
#pragma once

#include <QString>

namespace Wording {
// "0%", "3.4%", "57%".
QString percent(double percent);
// Memory, in steps of 1024: "64 MB", "1.2 GB".
QString memory(quint64 bytes);
// The part and the whole, with the unit once: "0.9 of 3.8 GB".
QString memoryOf(quint64 used, quint64 total);
// Through the network, in steps of 1000: "0 KB/s", "420 KB/s", "1.2 MB/s".
QString rate(double bytesPerSecond);
// "Less than a minute", "5 minutes", "2 hours 5 minutes", "3 days 4 hours".
QString duration(double seconds);
} // namespace Wording
