// The sound of a Bluetooth speaker, connected when the speaker linked
// without it.
//
// A speaker or headphones link to the computer in two steps: the link, which
// is when BlueZ says "Connected", and then the sound (A2DP) over it. When
// the speaker makes the link, as many do when they are switched on or when
// the computer comes back, it may leave the sound to the computer; and when
// the sound server is started again, the sound goes and the link stays.
// Neither BlueZ nor PipeWire connects the sound then, so the speaker is
// connected, and there is no sound output to choose.
//
// This is told by Bluetooth which speakers are linked and which have sound,
// and asks BlueZ for the sound of one that is without it for a few seconds;
// nothing is polled. It asks once more if that did not help, then leaves it
// until the next link. It never makes a link: a speaker that the person
// disconnected, or that plays for a phone, is left where it is.
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include <functional>
#include <map>
#include <memory>

class SpeakerSound : public QObject
{
    Q_OBJECT

public:
    // How long it waits, in milliseconds.
    struct Waits {
        int settle = 5000; // For sound that comes by itself, after the link,
        int retry = 10000; // and before it asks once more.
        int steady = 30000; // Sound that lasted this long did not fail.
    };
    // The speakers that are linked, by BlueZ's path, and whether each has
    // its sound.
    using Speakers = QHash<QString, bool>;
    // Given what went wrong, or nothing.
    using Done = std::function<void(const QString &error)>;
    // Asks BlueZ for a speaker's sound.
    using Connect = std::function<void(const QString &path, const Done &done)>;

    explicit SpeakerSound(Connect connect, QObject *parent = nullptr);
    SpeakerSound(Connect connect, const Waits &waits, QObject *parent = nullptr);
    ~SpeakerSound() override;

    // From BlueZ's devices, by path, and the paths of its media transports,
    // which are there while there is sound: the paired and trusted devices
    // that are linked and only take sound. A phone or a computer gives it.
    static Speakers speakers(const QHash<QString, QVariantMap> &devices, const QSet<QString> &transports);

    // The speakers as they are now.
    void update(const Speakers &speakers);

private:
    struct Link;
    void ask(const QString &path);
    void answered(const QString &path, int number, const QString &error);

    Connect m_connect;
    Waits m_waits;
    std::map<QString, std::unique_ptr<Link>> m_links;
    int m_count = 0;
};
