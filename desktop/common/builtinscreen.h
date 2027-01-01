// A screen that is part of the device, as the Whisplay's, by the name of its
// connector. Apps open in full screen there, and as windows on a monitor:
// labwc's rules in desktop/session do that for every app, but only once the
// window is there. An app that asks for it itself does not come up small
// first, with a page that is laid out twice:
//
//     openAsTheScreenHasIt(window);
#pragma once

#include <QGuiApplication>
#include <QScreen>
#include <QString>
#include <QStringList>
#include <QWindow>
#include <algorithm>

// As DisplayLogic::isBuiltIn has it, and labwc's rules.
inline bool isBuiltInScreen(const QString &name)
{
    return name.startsWith(QLatin1String("DSI-")) || name.startsWith(QLatin1String("eDP-"))
        || name.startsWith(QLatin1String("LVDS-"));
}

// With a monitor too, an app cannot know which its window will be on: then it
// leaves it to labwc.
inline bool onlyBuiltInScreens(const QStringList &names)
{
    return !names.isEmpty() && std::all_of(names.cbegin(), names.cend(), isBuiltInScreen);
}

inline void openAsTheScreenHasIt(QWindow *window)
{
    QStringList names;
    for (const QScreen *screen : QGuiApplication::screens())
        names << screen->name();
    if (onlyBuiltInScreens(names))
        window->showMaximized();
    else
        window->show();
}
