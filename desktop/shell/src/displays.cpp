#include "displays.h"

#include "logging.h"

namespace {
// How long the shell waits for the compositor to describe the screens as it
// starts, in ms: it answers at once, unless it is stuck.
constexpr int firstLook = 300;
// How long after the last word about the screens they count as settled, in
// ms: several screens can change in one go.
constexpr int settleTime = 50;
} // namespace

Displays::Displays(QObject *parent)
    : DisplayServer(lcDisplays(), parent)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(settleTime);
    connect(&m_settle, &QTimer::timeout, this, &Displays::settled);
    connect(this, &DisplayServer::changed, this, &Displays::settle);
    setTurnsOneOn(true);
    // Before the shell draws on the screens it knows which show the same.
    waitForScreens(firstLook);
}

void Displays::settle()
{
    m_settle.start();
}
