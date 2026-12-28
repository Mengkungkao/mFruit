#include "volume.h"
#include "logging.h"

#include <utility>

using namespace Qt::StringLiterals;

Volume::Volume(QObject *parent)
    : SoundServer("mFruit OS shell", "mfruit-shell", lcStatus(), parent)
{
    connect(this, &SoundServer::changed, this, &Volume::log);
    connect(this, &SoundServer::failed, this, [](const QString &message) { qCWarning(lcStatus).noquote() << message; });
}

void Volume::log()
{
    const QString line = !hasOutput() ? u"unavailable"_s
        : QString::number(SoundLogic::percent(volume())) + (muted() ? u"% muted"_s : u"% not muted"_s);
    if (line != std::exchange(m_logged, line))
        qCDebug(lcStatus).noquote() << "volume:" << line;
}
