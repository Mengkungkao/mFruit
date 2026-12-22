#include "pinned.h"

#include <QSettings>

using namespace Qt::StringLiterals;

QStringList Pinned::defaults()
{
    // Raspberry Pi OS's own apps first; the dock leaves out the ones that are
    // not installed.
    return {
        u"pcmanfm.desktop"_s, u"chromium.desktop"_s, u"chromium-browser.desktop"_s, u"firefox-esr.desktop"_s,
        u"lxterminal.desktop"_s, u"org.thonny.Thonny.desktop"_s, u"thonny.desktop"_s, u"geany.desktop"_s,
        u"mousepad.desktop"_s,
    };
}

QStringList Pinned::apps()
{
    // ~/.config/mfruitos/shell.conf, then /etc/xdg/mfruitos/shell.conf (the
    // native format's names: IniFormat would read shell.ini).
    QSettings settings(u"mfruitos"_s, u"shell"_s);
    const QVariant value = settings.value(u"Dock/pinned"_s);
    QStringList pinned = value.isValid() ? value.toStringList() : defaults();
    for (QString &id : pinned)
        id = id.trimmed();
    pinned.removeAll(QString());
    pinned.removeDuplicates();
    return pinned;
}
