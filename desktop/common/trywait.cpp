#include "trywait.h"

#include <QFile>

#include <ctime>
#include <unistd.h>

TryWait::TryWait(QObject *parent)
    : QObject(parent)
    , m_person(getuid())
    , m_folder(QStringLiteral("/var/lib/mfruitos-passcode"))
{
    QFile start(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (start.open(QIODevice::ReadOnly))
        m_start = start.readAll().trimmed();
    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &TryWait::look);
    look();
}

void TryWait::setPerson(uint person)
{
    if (person == m_person)
        return;
    m_person = person;
    Q_EMIT personChanged();
    look();
}

void TryWait::setFolder(const QString &folder)
{
    if (folder == m_folder)
        return;
    m_folder = folder;
    Q_EMIT folderChanged();
    look();
}

TryWait::Wait TryWait::read(const QByteArray &text, const QByteArray &start, qint64 now)
{
    const QList<QByteArray> words = text.simplified().split(' ');
    if (words.size() != 3)
        return {};
    bool endRead = false;
    bool takesRead = false;
    const qint64 end = words.at(1).toLongLong(&endRead);
    const int takes = words.at(2).toInt(&takesRead);
    if (!endRead || !takesRead || takes <= 0)
        return {};
    // Turned off meanwhile: it began again when the computer did.
    const qint64 left = words.at(0) == start ? end - now : takes - now;
    return left <= 0 ? Wait{} : Wait{int(qMin<qint64>(left, takes)), takes};
}

TryWait::Wait TryWait::wait(const char *ending) const
{
    QFile file(m_folder + QLatin1Char('/') + QString::number(m_person) + QLatin1String(ending));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    timespec now = {};
    clock_gettime(CLOCK_BOOTTIME, &now);
    return read(file.read(200), m_start, now.tv_sec);
}

void TryWait::look()
{
    const Wait passcode = wait(".wait");
    const Wait password = wait(".password-wait");
    if (passcode.left > 0 || password.left > 0)
        m_second.start();
    else
        m_second.stop();
    if (passcode == m_passcode && password == m_password)
        return;
    m_passcode = passcode;
    m_password = password;
    Q_EMIT changed();
}
