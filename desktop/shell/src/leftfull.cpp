#include "leftfull.h"

#include "logging.h"

#include <QSettings>

using namespace Qt::StringLiterals;

static constexpr qsizetype atMost = 100;

LeftFull::LeftFull()
    : m_apps(QSettings(u"mfruitos"_s, u"windows"_s).value(u"FullScreen/apps"_s).toStringList())
{
    m_apps.removeAll(QString());
}

void LeftFull::note(const QString &appId, bool full)
{
    if (appId.isEmpty() || (full ? !m_apps.isEmpty() && m_apps.first() == appId : !m_apps.contains(appId)))
        return;
    m_apps.removeAll(appId);
    if (full)
        m_apps.prepend(appId);
    m_apps.resize(qMin(m_apps.size(), atMost));
    QSettings settings(u"mfruitos"_s, u"windows"_s);
    settings.setValue(u"FullScreen/apps"_s, m_apps);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        qCWarning(lcWindows).noquote() << "windows: cannot write" << settings.fileName();
}
