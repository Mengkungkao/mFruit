#include "speakersound.h"
#include "logging.h"

#include <QPointer>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// How often it asks before it leaves a speaker alone.
constexpr int enough = 2;

// A2DP's two ends, as BlueZ writes them.
const QString takesSound = u"0000110b-0000-1000-8000-00805f9b34fb"_s;
const QString givesSound = u"0000110a-0000-1000-8000-00805f9b34fb"_s;

} // namespace

// A speaker, for as long as it is linked.
struct SpeakerSound::Link {
    // Tells it from an earlier link of the same speaker.
    int number = 0;
    QTimer timer;
    bool sound = false;
    QElapsedTimer sinceSound;
    // BlueZ has been asked, and has not answered.
    bool asking = false;
    int asked = 0;
};

SpeakerSound::SpeakerSound(Connect connect, QObject *parent)
    : SpeakerSound(std::move(connect), Waits{}, parent)
{
}

SpeakerSound::SpeakerSound(Connect connect, const Waits &waits, QObject *parent)
    : QObject(parent)
    , m_connect(std::move(connect))
    , m_waits(waits)
{
}

SpeakerSound::~SpeakerSound() = default;

SpeakerSound::Speakers SpeakerSound::speakers(const QHash<QString, QVariantMap> &devices,
                                              const QSet<QString> &transports)
{
    Speakers speakers;
    for (auto it = devices.cbegin(); it != devices.cend(); ++it) {
        const auto is = [&](const QString &name) { return it->value(name).toBool(); };
        if (!is(u"Connected"_s) || !is(u"Paired"_s) || !is(u"Trusted"_s) || is(u"Blocked"_s))
            continue;
        const QStringList uuids = it->value(u"UUIDs"_s).toStringList();
        if (!uuids.contains(takesSound, Qt::CaseInsensitive) || uuids.contains(givesSound, Qt::CaseInsensitive))
            continue;
        const QString below = it.key() + u'/';
        speakers.insert(it.key(), std::any_of(transports.cbegin(), transports.cend(),
                                              [&](const QString &path) { return path.startsWith(below); }));
    }
    return speakers;
}

void SpeakerSound::update(const Speakers &speakers)
{
    std::erase_if(m_links, [&](const auto &link) { return !speakers.contains(link.first); });
    for (auto it = speakers.cbegin(); it != speakers.cend(); ++it) {
        const QString path = it.key();
        std::unique_ptr<Link> &entry = m_links[path];
        const bool isNew = !entry;
        if (isNew) {
            entry = std::make_unique<Link>();
            entry->number = ++m_count;
            entry->timer.setSingleShot(true);
            connect(&entry->timer, &QTimer::timeout, this, [this, path] { ask(path); });
        }
        Link &link = *entry;
        const bool sound = it.value();
        if (!isNew && sound == link.sound)
            continue;
        link.sound = sound;
        if (sound) {
            link.timer.stop();
            link.sinceSound.start();
            if (link.asked > 0)
                qCInfo(lcSound) << "sound: the Bluetooth speaker's sound is connected";
            continue;
        }
        // It worked for a while: this is something new.
        if (!isNew && link.sinceSound.elapsed() >= m_waits.steady)
            link.asked = 0;
        if (!link.asking && link.asked < enough)
            link.timer.start(m_waits.settle);
    }
}

void SpeakerSound::ask(const QString &path)
{
    const auto it = m_links.find(path);
    if (it == m_links.end())
        return;
    Link &link = *it->second;
    link.asking = true;
    ++link.asked;
    qCInfo(lcSound) << "sound: a Bluetooth speaker is linked without its sound: connecting it";
    // The answer may come at once, or when this or the speaker has gone.
    m_connect(path, [self = QPointer(this), path, number = link.number](const QString &error) {
        if (self)
            self->answered(path, number, error);
    });
}

void SpeakerSound::answered(const QString &path, int number, const QString &error)
{
    const auto it = m_links.find(path);
    if (it == m_links.end() || it->second->number != number)
        return;
    Link &link = *it->second;
    link.asking = false;
    if (!error.isEmpty())
        qCInfo(lcSound).noquote() << "sound: BlueZ did not connect the speaker's sound:" << error;
    if (!link.sound && link.asked < enough)
        link.timer.start(m_waits.retry);
}
