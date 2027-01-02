#include "hatbutton.h"

#include "logging.h"

#include <QFile>
#include <QSocketNotifier>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <libudev.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

HatButton *HatButton::create(QQmlEngine *, QJSEngine *)
{
    return new HatButton(qEnvironmentVariable("MFRUIT_SHELL_BUTTON"));
}

QString HatButton::marked()
{
    QString path;
    udev *context = udev_new();
    if (!context)
        return path;
    udev_enumerate *devices = udev_enumerate_new(context);
    udev_enumerate_add_match_subsystem(devices, "input");
    udev_enumerate_add_match_property(devices, "MFRUITOS_BUTTON", "1");
    udev_enumerate_scan_devices(devices);
    if (udev_list_entry *first = udev_enumerate_get_list_entry(devices)) {
        if (udev_device *device = udev_device_new_from_syspath(context, udev_list_entry_get_name(first))) {
            path = QFile::decodeName(udev_device_get_devnode(device));
            udev_device_unref(device);
        }
    }
    udev_enumerate_unref(devices);
    udev_unref(context);
    return path;
}

HatButton::HatButton(const QString &path, QObject *parent)
    : QObject(parent)
    , m_path(path)
{
    m_again.setSingleShot(true);
    m_again.setInterval(lookAgain);
    connect(&m_again, &QTimer::timeout, this, &HatButton::open);
    m_hold.setSingleShot(true);
    m_hold.setInterval(holdTime);
    connect(&m_hold, &QTimer::timeout, this, &HatButton::hold);
    open();
}

HatButton::~HatButton()
{
    close();
}

void HatButton::open()
{
    const QString path = m_path.isEmpty() ? marked() : m_path;
    // No path is a file that is not there.
    m_fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0) {
        // No such HAT, or udev has not yet given it to the person.
        const int error = errno;
        if (--m_left > 0)
            m_again.start();
        else if (error != ENOENT)
            qCWarning(lcButton).noquote() << u"button: %1: %2"_s.arg(path, QString::fromLocal8Bit(std::strerror(error)));
        return;
    }
    // Setting the computer's clock makes no press longer.
    int clock = CLOCK_MONOTONIC;
    ::ioctl(m_fd, EVIOCSCLOCKID, &clock);
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &HatButton::read);
    qCInfo(lcButton).noquote() << "button: there is one," << path;
}

void HatButton::close()
{
    m_hold.stop();
    m_down = false;
    delete m_notifier;
    m_notifier = nullptr;
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

void HatButton::read()
{
    for (;;) {
        input_event event;
        const ssize_t size = ::read(m_fd, &event, sizeof event);
        if (size < 0 && errno == EINTR)
            continue;
        if (size < 0 && errno == EAGAIN)
            return;
        if (size != ssize_t(sizeof event)) {
            qCWarning(lcButton) << "button: it has gone";
            // Not from its own signal.
            m_notifier->setEnabled(false);
            QTimer::singleShot(0, this, [this] {
                close();
                m_left = looks;
                m_again.start();
            });
            return;
        }
        // Events were lost: whether it is still down is not known.
        if (event.type == EV_SYN && event.code == SYN_DROPPED) {
            swallow();
            continue;
        }
        if (event.type != EV_KEY)
            continue;
        const qint64 now = qint64(event.input_event_sec) * 1000 + event.input_event_usec / 1000;
        if (event.value == 1) {
            qCDebug(lcButton) << "button: pressed";
            m_down = true;
            m_since = now;
            m_hold.start();
            Q_EMIT pressed();
        } else if (event.value == 0 && m_down) {
            // The shell may have been busy as the time ran out.
            if (now - m_since >= holdTime) {
                hold();
                continue;
            }
            swallow();
            qCDebug(lcButton) << "button: clicked";
            Q_EMIT clicked();
        }
    }
}

void HatButton::hold()
{
    swallow();
    qCDebug(lcButton) << "button: held";
    Q_EMIT held();
}

void HatButton::swallow()
{
    m_hold.stop();
    m_down = false;
}
