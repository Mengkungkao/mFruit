#include "searchtext.h"

namespace SearchText {

QString fold(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    QString folded;
    folded.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.isMark())
            continue;
        folded.append(c);
    }
    return folded.toCaseFolded();
}

QStringList words(const QString &text)
{
    QStringList list;
    QString word;
    for (const QChar c : fold(text)) {
        if (c.isLetterOrNumber()) {
            word.append(c);
        } else if (!word.isEmpty()) {
            list.append(word);
            word.clear();
        }
    }
    if (!word.isEmpty())
        list.append(word);
    return list;
}

QString compact(const QString &text)
{
    return words(text).join(QString());
}

} // namespace SearchText
