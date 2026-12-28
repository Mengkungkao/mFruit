#include "displaysettings.h"

#include "logging.h"

DisplaySettings::DisplaySettings(QObject *parent)
    : DisplayServer(lcSettings(), parent)
{
}
