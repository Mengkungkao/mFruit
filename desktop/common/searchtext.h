// Text as search compares it, in Settings and mFruit Store: without case,
// accents and signs, so that "Wi-Fi", "wi fi" and "wifi" are alike.
#pragma once

#include <QString>
#include <QStringList>

namespace SearchText {
// Lower case, without accents.
QString fold(const QString &text);
// The words of a text, folded: runs of letters and digits.
QStringList words(const QString &text);
// The letters and digits alone, folded: "Wi-Fi" is "wifi".
QString compact(const QString &text);
} // namespace SearchText
