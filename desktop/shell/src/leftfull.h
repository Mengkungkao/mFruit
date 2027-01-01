// The apps whose window was last in full screen (maximised): on a monitor
// they open so again, as on a Mac. Kept in ~/.config/mfruitos/windows.conf,
// the latest first, at most a hundred.
#pragma once

#include <QStringList>

class LeftFull
{
public:
    LeftFull();
    bool has(const QString &appId) const { return m_apps.contains(appId); }
    // A person, or the app, has put its window in full screen or made it a
    // window again.
    void note(const QString &appId, bool full);

private:
    QStringList m_apps;
};
