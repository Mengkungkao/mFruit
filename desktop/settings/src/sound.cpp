#include "sound.h"
#include "logging.h"

Sound::Sound(QObject *parent)
    : SoundServer("Settings", "org.mfruitos.Settings", lcSettings(), parent)
{
}
