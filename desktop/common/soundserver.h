// The sound, from the sound server through the PulseAudio protocol (PipeWire
// serves it with pipewire-pulse): the outputs and inputs there are, which of
// them is used, and how loud it is. Settings' Sound and the shell's Volume
// are this, each under its own name.
//
// The server sends an event when any of it changes, and it is read again:
// nothing is polled. libpulse runs in a thread of its own; what it reads
// reaches this object's thread as a queued call. When the server goes away
// this waits for it to come back.
#pragma once

#include "soundlogic.h"

#include <QAbstractListModel>
#include <QHash>
#include <QLoggingCategory>
#include <QObject>
#include <QtQml/qqmlregistration.h>

struct pa_context;
struct pa_threaded_mainloop;

// Outputs, or inputs, in the order of their names.
class SoundDevices : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, DetailRole, CurrentRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Changes the rows to these, row by row, so the list keeps what has not
    // changed and the keyboard focus on it.
    void update(const QList<SoundLogic::Choice> &rows);
    // The name of the one in use, or "".
    QString current() const;

Q_SIGNALS:
    void countChanged();

private:
    QList<SoundLogic::Choice> m_rows;
};

// What the server says, read in one go.
struct SoundState {
    bool available = false;
    // How many volumes and mutes had been set from here when it was read, or
    // -1 while the server had not answered them all.
    int changes = -1;
    QString output;
    QString input;
    QList<SoundLogic::Info> outputs;
    QList<SoundLogic::Info> inputs;
    // By card and plug: the screen there, by its own name.
    QHash<QPair<quint32, QString>, QString> products;
};

class SoundServer : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    // A sound server answers.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(SoundDevices *outputs READ outputs CONSTANT)
    Q_PROPERTY(SoundDevices *inputs READ inputs CONSTANT)
    // The names of the ones in use, or "".
    Q_PROPERTY(QString outputName READ outputName NOTIFY changed)
    Q_PROPERTY(QString inputName READ inputName NOTIFY changed)
    // One is in use: its volume can be set.
    Q_PROPERTY(bool hasOutput READ hasOutput NOTIFY changed)
    Q_PROPERTY(bool hasInput READ hasInput NOTIFY changed)
    // Of the output in use: 0 is silent, 1 is 100%, and it can go over.
    Q_PROPERTY(double volume READ volume NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    // Of the input in use.
    Q_PROPERTY(double inputVolume READ inputVolume NOTIFY changed)
    Q_PROPERTY(bool inputMuted READ inputMuted NOTIFY changed)

public:
    // What the program is called to the sound server, and where this logs.
    SoundServer(const char *name, const char *id, const QLoggingCategory &log, QObject *parent = nullptr);
    ~SoundServer() override;

    bool available() const { return m_available; }
    SoundDevices *outputs() const { return m_outputs; }
    SoundDevices *inputs() const { return m_inputs; }
    QString outputName() const { return m_outputs->current(); }
    QString inputName() const { return m_inputs->current(); }
    bool hasOutput() const { return !m_output.id.isEmpty(); }
    bool hasInput() const { return !m_input.id.isEmpty(); }
    double volume() const { return m_output.volume; }
    bool muted() const { return m_output.muted; }
    double inputVolume() const { return m_input.volume; }
    bool inputMuted() const { return m_input.muted; }

    // Sound plays there from now on, what is playing too; the server keeps
    // the choice.
    Q_INVOKABLE void chooseOutput(const QString &id);
    Q_INVOKABLE void chooseInput(const QString &id);
    // From 0 to 1 (100%), on every channel. volume and muted are what was
    // asked for at once; what the server says of the time before is not
    // heeded, so that a slider does not jump back while it is moved.
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setInputVolume(double volume);
    Q_INVOKABLE void setInputMuted(bool muted);

    // Called in libpulse's thread, or with its lock held.
    void contextChanged();
    void read();
    void readDone();
    void changeDone();
    SoundState next;

Q_SIGNALS:
    void changed();
    // Something asked for did not happen; message says so to the person.
    void failed(const QString &message);

private:
    void connectToServer();
    void reconnect();
    void set(const SoundState &state);
    // Runs what with libpulse's lock held, if the server is there: it asks
    // the server something and gives the operation, or null.
    template<typename What>
    void ask(What what);
    // The same for a volume or mute, which calls changeDone when it is done.
    template<typename What>
    void change(What what);

    const QByteArray m_name;
    const QByteArray m_id;
    const QLoggingCategory &m_log;
    pa_threaded_mainloop *m_loop = nullptr;
    pa_context *m_context = nullptr;
    // Being read, and changed meanwhile; libpulse's thread, or its lock.
    bool m_reading = false;
    bool m_again = false;
    // Volumes and mutes that the server has not answered yet; likewise.
    int m_changing = 0;
    // How many there have been: set in this object's thread, with the lock.
    int m_changes = 0;

    SoundDevices *m_outputs;
    SoundDevices *m_inputs;
    bool m_available = false;
    // The ones in use; no id when there is none.
    SoundLogic::Info m_output;
    SoundLogic::Info m_input;
    QString m_logged;
};
