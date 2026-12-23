// The sound output's volume for the status bar, from the sound server
// through the PulseAudio protocol (PipeWire serves it with pipewire-pulse).
// The server sends an event when the default output or its volume changes:
// nothing is polled. libpulse runs in a thread of its own; the values reach
// the shell's thread as queued calls. Control Centre sets the volume and
// mutes the output.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

struct pa_threaded_mainloop;
struct pa_context;

class Volume : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // A sound server answers and has an output.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // The default output's volume: 0 is silent, 1 is full (100%), and it can
    // go over.
    Q_PROPERTY(double volume READ volume NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)

public:
    explicit Volume(QObject *parent = nullptr);
    ~Volume() override;

    bool available() const { return m_available; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }

    // Sets the default output's volume, from 0 to 1 (100%), on every
    // channel; volume follows when the server says so.
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void setMuted(bool muted);

    // Called in libpulse's thread.
    void contextChanged();
    void readDefaultSink();
    void post(bool available, double volume, bool muted, int channels);

Q_SIGNALS:
    void changed();

private:
    void connectToServer();
    void set(bool available, double volume, bool muted);

    pa_threaded_mainloop *m_loop = nullptr;
    pa_context *m_context = nullptr;

    bool m_available = false;
    double m_volume = 0;
    bool m_muted = false;
    // The default output's channels, as libpulse last said: set in its
    // thread, read with its lock held.
    int m_channels = 2;
};
