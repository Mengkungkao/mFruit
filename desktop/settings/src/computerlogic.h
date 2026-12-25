// What the About page says about this computer, from what the kernel, the
// system and the firmware have to say. No files and no D-Bus here.
#pragma once

#include <QByteArray>
#include <QString>

namespace ComputerLogic
{
// The memory on the board, as it is sold, from /proc/meminfo: "4 GB". The
// kernel counts less, without what the firmware, the graphics and it itself
// keep. "" when it does not say.
QString memoryText(const QByteArray &meminfo);

// mFruit OS's version, from os-release(5): "0.1 (Acerola)"; on another
// system that one's name with its version.
QString versionText(const QByteArray &release);

// The processor's temperature from a thermal zone's temp: "48 °C".
QString temperatureText(const QByteArray &thousandths);

// Whether the firmware slows the computer down: "None", "Now", "Earlier"
// (since it started), or "Not Available" with -1. flags are those of
// org.mfruitos.System1.Power.GetThrottled.
QString throttlingText(int flags);
// Why, and what helps; "" when it does not.
QString throttlingAdvice(int flags);

// What is wrong with a name for this computer; "" for a good one.
QString nameProblem(const QString &name);
}
