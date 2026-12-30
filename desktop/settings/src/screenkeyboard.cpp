#include "screenkeyboard.h"

#include <QFileInfo>

using namespace Qt::StringLiterals;

namespace {
// The tests point these at files of their own.
QString file(const char *variable, const QString &otherwise)
{
    const QString value = qEnvironmentVariable(variable);
    return value.isEmpty() ? otherwise : value;
}
} // namespace

ScreenKeyboard::ScreenKeyboard(QObject *parent)
    : QObject(parent)
    , m_offered(offered(file("MFRUIT_SETTINGS_OSK_AUTOSTART", u"/etc/xdg/autostart/squeekboard.desktop"_s),
                        file("MFRUIT_SETTINGS_OSK_SQUEEKBOARD", u"/usr/bin/squeekboard"_s)))
{
}

bool ScreenKeyboard::offered(const QString &autostart, const QString &program)
{
    const QFileInfo info(program);
    return QFileInfo::exists(autostart) && info.isFile() && info.isExecutable();
}
