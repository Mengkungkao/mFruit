#include "pinned.h"

#include "logging.h"

#include <QCoreApplication>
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

Pinned::Pinned(QObject *parent)
    : QObject(parent)
{
    reload();
}

Pinned *Pinned::instance()
{
    static Pinned *pinned = new Pinned(QCoreApplication::instance());
    return pinned;
}

void Pinned::reload()
{
    // ~/.config/mfruitos/shell.conf, then /etc/xdg/mfruitos/shell.conf (the
    // native format's names: IniFormat would read shell.ini). An empty list
    // is a choice too: it reads back as no value, under a key that is there.
    const QSettings settings(u"mfruitos"_s, u"shell"_s);
    const QString key = u"Dock/pinned"_s;
    QStringList apps = settings.contains(key) ? settings.value(key).toStringList() : defaults();
    for (QString &id : apps)
        id = id.trimmed();
    apps.removeAll(QString());
    apps.removeDuplicates();
    if (apps == m_apps)
        return;
    m_apps = apps;
    Q_EMIT changed();
}

void Pinned::add(const QString &id)
{
    if (!id.isEmpty() && !m_apps.contains(id))
        set(m_apps + QStringList{id});
}

void Pinned::remove(const QString &id)
{
    if (!m_apps.contains(id))
        return;
    QStringList apps = m_apps;
    apps.removeAll(id);
    set(apps);
}

void Pinned::put(const QString &id, const QString &before)
{
    if (id.isEmpty() || id == before)
        return;
    QStringList apps = m_apps;
    apps.removeAll(id);
    const qsizetype at = apps.indexOf(before);
    apps.insert(at < 0 ? apps.size() : at, id);
    if (apps != m_apps)
        set(apps);
}

void Pinned::reset()
{
    QSettings settings(u"mfruitos"_s, u"shell"_s);
    // Only from the person's own file.
    settings.remove(u"Dock/pinned"_s);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        qCWarning(lcDock).noquote() << "dock: cannot write" << settings.fileName();
    qCDebug(lcDock) << "dock: back to its first apps";
    reload();
}

void Pinned::set(const QStringList &apps)
{
    m_apps = apps;
    QSettings settings(u"mfruitos"_s, u"shell"_s);
    settings.setValue(u"Dock/pinned"_s, apps);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        qCWarning(lcDock).noquote() << "dock: cannot write" << settings.fileName();
    Q_EMIT changed();
}
