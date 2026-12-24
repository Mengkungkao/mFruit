#include "rfkill.h"

#include <QFile>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/rfkill.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace rfkill {

QString devicePath()
{
    const QString path = qEnvironmentVariable("MFRUIT_RFKILL_DEVICE");
    return path.isEmpty() ? u"/dev/rfkill"_s : path;
}

QString unblock(Type type)
{
    const QString path = devicePath();
    const int fd = ::open(QFile::encodeName(path).constData(), O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return u"%1: %2"_s.arg(path, QString::fromLocal8Bit(std::strerror(errno)));
    // The first version of the event, which every kernel takes.
    struct rfkill_event event = {};
    event.type = type;
    event.op = RFKILL_OP_CHANGE_ALL;
    event.soft = 0;
    const ssize_t written = ::write(fd, &event, RFKILL_EVENT_SIZE_V1);
    const int error = errno;
    ::close(fd);
    if (written != RFKILL_EVENT_SIZE_V1)
        return u"%1: %2"_s.arg(path, written < 0 ? QString::fromLocal8Bit(std::strerror(error)) : u"short write"_s);
    return QString();
}

} // namespace rfkill
