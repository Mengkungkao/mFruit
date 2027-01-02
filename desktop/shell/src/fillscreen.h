// Which windows have come to a built-in screen from another one, apart from
// the windows so that the tests can check it without a compositor. A small
// built-in screen shows apps in full screen: the compositor opens them so
// (rc.xml). One that comes there later, because the monitor it was on was
// pulled out or turned off, keeps the size it had there, and is cut off.
#pragma once

#include <QStringList>

#include <algorithm>

struct FillScreen
{
    // Whether it is on another screen than a built-in one, as last seen.
    bool elsewhere = false;

    // The window is on these screens now: whether it should fill the one it
    // has come to. Only once each time: a person can make it smaller there.
    // One that is put away is asked about again when it is back.
    template<typename BuiltIn>
    bool cameTo(const QStringList &screens, bool minimized, BuiltIn isBuiltIn)
    {
        // Between two screens, or on one that is not known yet.
        if (screens.isEmpty())
            return false;
        if (!std::all_of(screens.cbegin(), screens.cend(), isBuiltIn)) {
            elsewhere = true;
            return false;
        }
        if (!elsewhere || minimized)
            return false;
        elsewhere = false;
        return true;
    }
};
