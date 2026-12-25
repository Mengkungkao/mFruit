#include "mocksound.h"

#include <QDeadlineTimer>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

using namespace Qt::StringLiterals;

MockSound::~MockSound()
{
    stop();
}

bool MockSound::available()
{
    return !QStandardPaths::findExecutable(u"pulseaudio"_s).isEmpty()
        && !QStandardPaths::findExecutable(u"pactl"_s).isEmpty();
}

void MockSound::isolate()
{
    qputenv("PULSE_SERVER", "unix:/nonexistent/mfruit-tests");
}

bool MockSound::start()
{
    const QString socket = m_dir.filePath(u"s"_s);
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &name : {u"PULSE_SERVER"_s, u"DISPLAY"_s, u"WAYLAND_DISPLAY"_s})
        environment.remove(name);
    environment.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path=/nonexistent"_s);
    environment.insert(u"DBUS_SYSTEM_BUS_ADDRESS"_s, u"unix:path=/nonexistent"_s);
    environment.insert(u"HOME"_s, m_dir.path());
    environment.insert(u"XDG_CONFIG_HOME"_s, m_dir.path());
    environment.insert(u"XDG_RUNTIME_DIR"_s, m_dir.path());
    m_server.setProcessEnvironment(environment);
    m_server.setProcessChannelMode(QProcess::MergedChannels);
    m_server.setStandardOutputFile(m_dir.filePath(u"log"_s), QIODevice::Append);
    // -n: only the modules named here.
    m_server.start(u"pulseaudio"_s,
                   {u"-n"_s, u"--daemonize=no"_s, u"--exit-idle-time=-1"_s, u"--log-target=stderr"_s,
                    u"--load=module-native-protocol-unix auth-anonymous=1 socket="_s + socket});
    qputenv("PULSE_SERVER", "unix:" + QFile::encodeName(socket));
    const QDeadlineTimer deadline(10000);
    while (!pactl({u"info"_s}).contains(u"Server Name"_s)) {
        if (deadline.hasExpired() || m_server.state() == QProcess::NotRunning) {
            QFile log(m_dir.filePath(u"log"_s));
            m_why = m_server.errorString() + u'\n'
                + (log.open(QIODevice::ReadOnly) ? QString::fromUtf8(log.readAll()) : QString());
            stop();
            return false;
        }
        QThread::msleep(50);
    }
    return true;
}

void MockSound::stop()
{
    m_modules.clear();
    if (m_server.state() == QProcess::NotRunning)
        return;
    m_server.terminate();
    if (!m_server.waitForFinished(3000)) {
        m_server.kill();
        m_server.waitForFinished(1000);
    }
}

void MockSound::reset()
{
    const QStringList ids = m_modules.keys();
    for (const QString &id : ids)
        remove(id);
}

void MockSound::addOutput(const QString &id, const QString &description, const QString &properties)
{
    m_modules[id] = pactl({u"load-module"_s, u"module-null-sink"_s, u"sink_name="_s + id,
                           u"sink_properties=\"device.description='%1' %2\""_s.arg(description, properties)});
}

void MockSound::addInput(const QString &id, const QString &description)
{
    m_modules[id] = pactl({u"load-module"_s, u"module-null-source"_s, u"source_name="_s + id,
                           u"description='%1'"_s.arg(description)});
}

void MockSound::remove(const QString &id)
{
    pactl({u"unload-module"_s, m_modules.take(id)});
}

QString MockSound::output() const
{
    return pactl({u"get-default-sink"_s});
}

QString MockSound::input() const
{
    return pactl({u"get-default-source"_s});
}

void MockSound::setOutput(const QString &id)
{
    pactl({u"set-default-sink"_s, id});
}

int MockSound::volume(const QString &id, const QString &kind) const
{
    static const QRegularExpression percent(u"(\\d+)%"_s);
    const QRegularExpressionMatch match = percent.match(pactl({u"get-%1-volume"_s.arg(kind), id}));
    return match.hasMatch() ? match.captured(1).toInt() : -1;
}

void MockSound::setVolume(const QString &id, int percent, const QString &kind)
{
    pactl({u"set-%1-volume"_s.arg(kind), id, QString::number(percent) + u'%'});
}

bool MockSound::muted(const QString &id, const QString &kind) const
{
    return pactl({u"get-%1-mute"_s.arg(kind), id}).contains(u"yes"_s);
}

void MockSound::setMuted(const QString &id, bool muted, const QString &kind)
{
    pactl({u"set-%1-mute"_s.arg(kind), id, muted ? u"1"_s : u"0"_s});
}

QString MockSound::pactl(const QStringList &arguments) const
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
    environment.insert(u"PULSE_SERVER"_s, u"unix:"_s + m_dir.filePath(u"s"_s));
    process.setProcessEnvironment(environment);
    process.start(u"pactl"_s, arguments);
    process.waitForFinished(5000);
    return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
}
