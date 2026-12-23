// The order of the app switcher, apart from the windows so that the tests
// can check it without a compositor: by when each window was last active,
// most recent first, then those never seen active, highest ID (newest)
// first.
#pragma once

#include <QList>

#include <algorithm>

struct Recency
{
    int id;
    // When the window was last seen active: larger is more recent, 0 never.
    quint64 recent;
};

inline QList<int> recentOrder(QList<Recency> windows)
{
    std::stable_sort(windows.begin(), windows.end(), [](const Recency &a, const Recency &b) {
        if (a.recent != b.recent)
            return a.recent > b.recent;
        return a.id > b.id;
    });
    QList<int> ids;
    ids.reserve(windows.size());
    for (const Recency &w : std::as_const(windows))
        ids << w.id;
    return ids;
}
