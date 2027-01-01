// Which window is in front on a screen, apart from the windows so that the
// tests can check it without a compositor: of those that are on it and not
// minimised, the one active last; among those never seen active, the newest.
#pragma once

#include "recency.h"

#include <QStringList>

struct OnScreen
{
    Recency window;
    bool minimized;
    QStringList screens;
};

// Its ID, or 0 for none.
inline int frontOf(const QList<OnScreen> &windows, const QString &screen)
{
    QList<Recency> here;
    for (const OnScreen &w : windows) {
        if (!w.minimized && w.screens.contains(screen))
            here << w.window;
    }
    const QList<int> order = recentOrder(here);
    return order.isEmpty() ? 0 : order.first();
}
