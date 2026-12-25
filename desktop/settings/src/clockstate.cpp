#include "clockstate.h"

#include <QDir>

#include <chrono>
#include <sys/timex.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// The error from which the kernel, and timedated, take the clock for not
// set: 16 seconds.
constexpr long notSet = 16'000'000;

// Reads only: with no modes, adjtimex() needs no rights.
long kernelsMaxError()
{
    timex state{};
    return adjtimex(&state) < 0 ? notSet : state.maxerror;
}

} // namespace

ClockState::ClockState(QObject *parent)
    : ClockState(kernelsMaxError, u"/sys/class/rtc"_s, parent)
{
}

ClockState::ClockState(MaxError maxError, const QString &clocks, QObject *parent)
    : QObject(parent)
    , m_maxError(std::move(maxError))
    , m_synchronised(isSynchronised(m_maxError()))
    , m_keepsTime(!QDir(clocks).entryList({u"rtc*"_s}, QDir::Dirs | QDir::System).isEmpty())
{
    m_timer.setInterval(1s);
    connect(&m_timer, &QTimer::timeout, this, &ClockState::look);
}

void ClockState::setActive(bool active)
{
    if (active == m_timer.isActive())
        return;
    if (active) {
        look();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    Q_EMIT activeChanged();
}

bool ClockState::isSynchronised(long maxError)
{
    return maxError < notSet;
}

void ClockState::look()
{
    const bool synchronised = isSynchronised(m_maxError());
    if (synchronised == m_synchronised)
        return;
    m_synchronised = synchronised;
    Q_EMIT synchronisedChanged();
}
