// The sound for the status bar, its Sound menu and Control Centre: the
// volume and mute of the output in use, and which outputs and microphones
// there are to choose from.
#pragma once

#include "soundserver.h"

#include <QtQml/qqmlregistration.h>

class Volume : public SoundServer
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Volume(QObject *parent = nullptr);

private:
    void log();

    QString m_logged;
};
