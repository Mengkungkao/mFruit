// The screens, for the Display page and the summary in the list of pages.
#pragma once

#include "displayserver.h"

class DisplaySettings : public DisplayServer
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit DisplaySettings(QObject *parent = nullptr);
};
