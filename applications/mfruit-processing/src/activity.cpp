#include "activity.h"

#include "logging.h"
#include "procreader.h"
#include "wording.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <csignal>

using namespace Qt::StringLiterals;

int Activity::everyMs = 2000;
int Activity::firstMs = 500;

namespace {

const QString ourAppId = u"org.mfruitos.Processing"_s;

// The fair memory is slow to read: every third look.
constexpr int fairEvery = 3;
// The line has a point for each look: after a longer pause it starts again.
constexpr double pauseSeconds = 10;

// In degrees Celsius. The processors of small computers slow down to stay
// below about 80 to 85.
constexpr double warm = 70;
constexpr double hot = 80;

} // namespace

Lookout::Lookout(const QString &root)
    : m_root(root)
{
}

Lookout::~Lookout() = default;

void Lookout::look(bool fairMemory)
{
    if (!m_reader)
        m_reader = std::make_unique<ProcReader>(m_root);
    Q_EMIT looked(m_reader->read(fairMemory));
}

Activity::Activity(const QString &root, int me, AppWindows *windows, QObject *parent)
    : QObject(parent)
    , m_windows(windows)
    , m_names(new Names(me, this))
    , m_list(new ActivityList(this))
    , m_chosen(new Chosen(this))
    , m_processor(new Meter(0, 100, false, &Wording::percent, this))
    , m_memory(new Meter(0, 100, false, &Wording::percent, this))
    , m_network(new Meter(0, 100e3, true, &Wording::rate, this))
    , m_temperature(new Meter(30, 90, false, [](double v) { return u"%1 °C"_s.arg(qRound(v)); }, this))
    , m_lookout(new Lookout(root))
{
    qRegisterMetaType<Snapshot>();
    m_lookout->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_lookout, &QObject::deleteLater);
    connect(m_lookout, &Lookout::looked, this, &Activity::take);
    m_thread.setObjectName(u"lookout"_s);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &Activity::look);
    connect(m_windows, &AppWindows::changed, this, &Activity::followWindow);
    connect(&m_look, &DesktopLook::changed, this, &Activity::lookChanged);
}

Activity::~Activity()
{
    m_thread.quit();
    m_thread.wait();
}

void Activity::setWatching(bool watching)
{
    if (watching == m_watching)
        return;
    m_watching = watching;
    if (watching && !m_thread.isRunning()) {
        m_thread.start(QThread::LowPriority);
        m_names->start();
    }
    Q_EMIT watchingChanged();
    followWindow();
}

// A window that is minimised is still open, for Qt.
void Activity::followWindow()
{
    bool minimised = false;
    const QList<OpenWindow> windows = m_windows->windows();
    for (const OpenWindow &window : windows)
        minimised = minimised || (window.appId == ourAppId && window.minimised);
    if (m_chosen->there())
        m_chosen->setHasWindow(!AppWindows::of(m_chosen->entry().appId, windows, m_names->directory()).isEmpty());

    const bool awake = m_watching && !minimised;
    if (awake == m_awake)
        return;
    m_awake = awake;
    qCDebug(lcProcessing) << (awake ? "looking" : "resting");
    if (awake) {
        m_tally.reset();
        look();
    } else {
        m_timer.stop();
    }
}

void Activity::look()
{
    if (m_looking)
        return;
    m_looking = true;
    const bool fair = m_looks++ % fairEvery == 0;
    QMetaObject::invokeMethod(m_lookout, [lookout = m_lookout, fair] { lookout->look(fair); });
}

void Activity::take(const Snapshot &snapshot)
{
    m_looking = false;
    if (!m_awake)
        return;
    const QList<Entry> entries = m_tally.add(snapshot, m_names->directory());
    m_names->lookUp(m_tally.unknownSystemUnits(), m_tally.unknownPersonalUnits(), m_tally.unknownApps());
    // One look says nothing about the use of the processor: a second one
    // comes soon.
    m_timer.start(m_tally.primed() ? everyMs : firstMs);
    if (m_tally.primed()) {
        m_list->update(entries);
        logList();
        showFigures(snapshot);
        showChosen();
        if (!m_ready) {
            m_ready = true;
            Q_EMIT readyChanged();
        }
    }
    m_last = snapshot;
}

void Activity::logList()
{
    if (!lcProcessing().isDebugEnabled())
        return;
    QStringList names;
    for (int row = 0; row < m_list->rowCount(); ++row)
        names << m_list->data(m_list->index(row), ActivityList::NameRole).toString();
    if (names == m_logged && m_ready)
        return;
    m_logged = names;
    qCDebug(lcProcessing).noquote() << "list:" << (names.isEmpty() ? u"nothing"_s : names.join(u", "_s));
}

void Activity::showFigures(const Snapshot &now)
{
    const Change change = changeBetween(m_last, now);
    if (change.seconds > pauseSeconds) {
        for (Meter *meter : {m_processor, m_memory, m_network, m_temperature})
            meter->clear();
    }
    m_processor->add(change.processor, now.cores == 1 ? u"1 core"_s : u"%1 cores"_s.arg(now.cores));
    if (now.memoryTotal > 0)
        m_memory->add(100.0 * double(now.memoryUsed) / double(now.memoryTotal), Wording::memory(now.memoryUsed),
                      u"of "_s + Wording::memory(now.memoryTotal));
    m_network->add(change.received + change.sent, u"↓ "_s + Wording::rate(change.received),
                   u"↑ "_s + Wording::rate(change.sent));
    if (now.temperature.has_value()) {
        const double degrees = *now.temperature;
        m_temperature->add(degrees, degrees >= hot ? u"Hot"_s : degrees >= warm ? u"Warm"_s : u"Normal"_s, degrees >= hot);
    } else {
        m_temperature->setUnavailable();
    }
}

void Activity::showChosen()
{
    if (!m_chosen->there())
        return;
    if (const Entry *entry = m_list->entry(m_chosen->key())) {
        m_chosen->set(*entry, !AppWindows::of(entry->appId, m_windows->windows(), m_names->directory()).isEmpty());
        return;
    }
    const QString name = m_chosen->name();
    m_chosen->clear();
    qCDebug(lcProcessing).noquote() << "ended:" << name;
    Q_EMIT ended(name);
}

void Activity::choose(const QString &key)
{
    const Entry *entry = m_list->entry(key);
    if (entry == nullptr) {
        m_chosen->clear();
        return;
    }
    const auto windows = AppWindows::of(entry->appId, m_windows->windows(), m_names->directory());
    qCDebug(lcProcessing).noquote() << "details:" << entry->name << "with" << windows.size() << "windows";
    m_chosen->set(*entry, !windows.isEmpty());
}

void Activity::unchoose()
{
    m_chosen->clear();
}

void Activity::quit()
{
    if (!m_chosen->canQuit())
        return;
    const QList<int> windows = AppWindows::of(m_chosen->entry().appId, m_windows->windows(), m_names->directory());
    qCDebug(lcProcessing).noquote() << "quit" << m_chosen->entry().appId << "with" << windows.size() << "windows";
    m_chosen->setAsked();
    for (const int window : windows)
        m_windows->close(window);
    if (windows.isEmpty())
        signalUnits(SIGTERM);
}

void Activity::forceQuit()
{
    if (!m_chosen->canQuit())
        return;
    qCDebug(lcProcessing).noquote() << "force quit" << m_chosen->entry().appId;
    m_chosen->setAsked();
    signalUnits(SIGKILL);
}

void Activity::signalUnits(int signal)
{
    const QString name = m_chosen->name();
    const QStringList units = m_chosen->entry().units;
    for (const QString &unit : units) {
        auto call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                   u"org.freedesktop.systemd1.Manager"_s, u"KillUnit"_s);
        call << unit << u"all"_s << signal;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name, unit] {
            watcher->deleteLater();
            const QDBusPendingReply<> reply = *watcher;
            // It ended by itself meanwhile.
            if (!reply.isError() || reply.error().name() == "org.freedesktop.systemd1.NoSuchUnit"_L1)
                return;
            qCWarning(lcProcessing).noquote() << "cannot end" << unit + u':' << reply.error().message();
            Q_EMIT failed(name, reply.error().message());
        });
    }
}
