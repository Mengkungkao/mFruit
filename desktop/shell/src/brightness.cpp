#include "brightness.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QSocketNotifier>

#include <algorithm>
#include <cmath>
#include <optional>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
QString classRoot()
{
    // The tests point this at made-up backlights.
    const QString root = qEnvironmentVariable("MFRUIT_SHELL_BACKLIGHT");
    return root.isEmpty() ? u"/sys/class/backlight"_s : root;
}

std::optional<int> readNumber(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    bool ok = false;
    const int value = file.readAll().trimmed().toInt(&ok);
    return ok ? std::optional<int>(value) : std::nullopt;
}

std::optional<int> readNumber(int fd)
{
    char text[32] = {};
    if (::lseek(fd, 0, SEEK_SET) < 0)
        return std::nullopt;
    const ssize_t length = ::read(fd, text, sizeof text - 1);
    if (length <= 0)
        return std::nullopt;
    bool ok = false;
    const int value = QByteArray(text, int(length)).trimmed().toInt(&ok);
    return ok ? std::optional<int>(value) : std::nullopt;
}

// systemd-backlight's order: firmware, then platform, then raw.
int rank(const QString &dir)
{
    QFile file(dir + u"/type"_s);
    const QByteArray type = file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
    if (type == "firmware")
        return 0;
    if (type == "platform")
        return 1;
    if (type == "raw")
        return 2;
    return 3;
}

int lowest(int max)
{
    return std::max(1, int(std::lround(max * 0.05)));
}
} // namespace

Brightness::Brightness(QObject *parent)
    : QObject(parent)
    , m_root(classRoot())
    , m_files(new QFileSystemWatcher(this))
{
    // sysfs tells of a change by waking poll() on the file; a plain file, as
    // in the tests, through inotify.
    connect(m_files, &QFileSystemWatcher::fileChanged, this, &Brightness::read);
    rescan();
    if (m_name.isEmpty())
        qCDebug(lcControl) << "brightness: no backlight";
}

Brightness::~Brightness()
{
    stopWatching();
}

QString Brightness::pick(const QString &classDir)
{
    const QDir root(classDir);
    const QStringList names = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QString best;
    int bestRank = 99;
    for (const QString &name : names) {
        const QString dir = root.filePath(name);
        const std::optional<int> max = readNumber(dir + u"/max_brightness"_s);
        if (!max || *max <= 0 || !readNumber(dir + u"/actual_brightness"_s))
            continue;
        const int r = rank(dir);
        if (r < bestRank) {
            best = name;
            bestRank = r;
        }
    }
    return best;
}

int Brightness::toRaw(double value, int max)
{
    const int low = lowest(max);
    if (max <= low)
        return max;
    return int(std::lround(low + std::clamp(value, 0.0, 1.0) * (max - low)));
}

double Brightness::fromRaw(int raw, int max)
{
    const int low = lowest(max);
    if (max <= low)
        return raw >= max ? 1.0 : 0.0;
    return std::clamp(double(raw - low) / (max - low), 0.0, 1.0);
}

void Brightness::stopWatching()
{
    delete m_notifier;
    m_notifier = nullptr;
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    if (!m_files->files().isEmpty())
        m_files->removePaths(m_files->files());
}

void Brightness::rescan()
{
    const QString name = pick(m_root);
    if (name == m_name && (name.isEmpty() || m_fd >= 0))
        return;
    stopWatching();
    m_name = name;
    m_max = 0;
    if (!name.isEmpty()) {
        const QString dir = m_root + u'/' + name;
        m_max = readNumber(dir + u"/max_brightness"_s).value_or(0);
        const QString actual = dir + u"/actual_brightness"_s;
        m_fd = ::open(QFile::encodeName(actual).constData(), O_RDONLY | O_CLOEXEC);
        if (m_fd >= 0) {
            readNumber(m_fd); // poll() wakes for changes after a read
            m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Exception, this);
            connect(m_notifier, &QSocketNotifier::activated, this, &Brightness::read);
        }
        m_files->addPath(actual);
        qCDebug(lcControl).noquote() << "brightness: backlight" << name << "up to" << m_max;
    } else {
        qCDebug(lcControl) << "brightness: no backlight";
    }
    read();
    Q_EMIT changed();
}

void Brightness::read()
{
    if (m_name.isEmpty())
        return;
    const std::optional<int> raw = m_fd >= 0 ? readNumber(m_fd)
                                             : readNumber(m_root + u'/' + m_name + u"/actual_brightness"_s);
    if (!raw)
        return;
    const double value = fromRaw(*raw, m_max);
    if (value == m_value)
        return;
    m_value = value;
    qCDebug(lcControl).noquote() << "brightness:" << m_name << *raw << "of" << m_max;
    Q_EMIT changed();
}

void Brightness::setBrightness(double brightness)
{
    if (m_name.isEmpty())
        return;
    const int raw = toRaw(brightness, m_max);
    const double value = fromRaw(raw, m_max);
    if (value != m_value) {
        m_value = value;
        Q_EMIT changed();
    }
    if (m_inFlight)
        m_pending = raw;
    else
        send(raw);
}

void Brightness::send(int raw)
{
    m_inFlight = true;
    ++m_calls;
    qCDebug(lcControl) << "control centre: brightness" << raw;
    const QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        // No answer would ever come: refused, after this call returns, as a
        // reply would be.
        QMetaObject::invokeMethod(this, [this] { finish(u"no system bus"_s); }, Qt::QueuedConnection);
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.freedesktop.login1"_s,
                                                          u"/org/freedesktop/login1/session/auto"_s,
                                                          u"org.freedesktop.login1.Session"_s, u"SetBrightness"_s);
    message << u"backlight"_s << m_name << uint(raw);
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        finish(reply.isError() ? reply.error().message() : QString());
    });
}

void Brightness::finish(const QString &error)
{
    m_inFlight = false;
    if (!error.isEmpty())
        qCWarning(lcControl).noquote() << "logind refused brightness -" << error;
    if (m_pending >= 0) {
        const int next = m_pending;
        m_pending = -1;
        send(next);
        return;
    }
    // Refused: back to what the backlight says.
    if (!error.isEmpty())
        read();
}
