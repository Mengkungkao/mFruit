// The sound, for the Sound page and the output in the list of pages.
#pragma once

#include "soundserver.h"

class Sound : public SoundServer
{
    Q_OBJECT
    QML_ELEMENT
    // For the list of pages: the output in use, or "".
    Q_PROPERTY(QString summary READ summary NOTIFY changed)

public:
    explicit Sound(QObject *parent = nullptr);

    QString summary() const { return outputName(); }
};
