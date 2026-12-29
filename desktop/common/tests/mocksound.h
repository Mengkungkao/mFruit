// For the tests: a sound server of their own, PulseAudio with outputs and
// inputs that play and record nothing, on a socket in a folder of its own,
// and calls to set it up and see what it was asked (pactl). It loads no
// module that knows a sound card, and has no D-Bus.
//
// isolate() points libpulse nowhere, so that nothing can reach the
// computer's own sound server; start() points it here. Both must run before
// anything uses the sound. Without pulseaudio or pactl, available() is false
// and the tests that need them skip.
#pragma once

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>

class MockSound : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~MockSound() override;

    static bool available();
    static void isolate();
    // False (with why()) if the server did not start.
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    QString why() const { return m_why; }

    // No outputs and no inputs.
    Q_INVOKABLE void reset();
    // properties are PulseAudio's, such as "device.api=bluez".
    Q_INVOKABLE void addOutput(const QString &id, const QString &description, const QString &properties = {});
    Q_INVOKABLE void addInput(const QString &id, const QString &description);
    Q_INVOKABLE void remove(const QString &id);

    // The ones in use.
    Q_INVOKABLE QString output() const;
    Q_INVOKABLE QString input() const;
    Q_INVOKABLE void setOutput(const QString &id);
    // In percent; kind is "sink" for an output, "source" for an input.
    Q_INVOKABLE int volume(const QString &id, const QString &kind = QStringLiteral("sink")) const;
    Q_INVOKABLE void setVolume(const QString &id, int percent, const QString &kind = QStringLiteral("sink"));
    Q_INVOKABLE bool muted(const QString &id, const QString &kind = QStringLiteral("sink")) const;
    Q_INVOKABLE void setMuted(const QString &id, bool muted, const QString &kind = QStringLiteral("sink"));

private:
    QString pactl(const QStringList &arguments) const;

    QTemporaryDir m_dir;
    QProcess m_server;
    // The module of each output and input.
    QHash<QString, QString> m_modules;
    QString m_why;
};
