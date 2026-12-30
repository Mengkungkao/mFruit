#include "storage.h"
#include "applauncher.h"
#include "logging.h"

#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

StoragePlaces &places()
{
    static StoragePlaces current = StoragePlaces::own();
    return current;
}

// What a program says, or nothing when it does not run or is stopped.
QByteArray outputOf(const QString &program, const QStringList &arguments, const std::function<bool()> &stopped)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, arguments, QIODevice::ReadOnly);
    if (!process.waitForStarted())
        return {};
    while (!process.waitForFinished(100)) {
        if (process.state() == QProcess::NotRunning)
            break;
        if (stopped()) {
            process.kill();
            process.waitForFinished();
            return {};
        }
    }
    return process.readAllStandardOutput();
}

const QStringList order{u"apps"_s, u"files"_s, u"packages"_s, u"bin"_s};

} // namespace

StoragePlaces StoragePlaces::own()
{
    const QString home = QDir::homePath();
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return {u"/"_s,
            home,
            data + u"/Trash"_s,
            u"/usr/share/applications"_s,
            {u"/opt"_s, u"/usr/local"_s, u"/var/lib/flatpak"_s, data + u"/flatpak"_s},
            u"/var/cache/apt/archives"_s,
            u"dpkg-query"_s,
            StorageLogic::space,
            [] { return AppLauncher::appFor(u"inode/directory"_s); }};
}

const StoragePlaces &StoragePlaces::current()
{
    return places();
}

void StoragePlaces::use(const StoragePlaces &other)
{
    places() = other;
}

Storage::Storage(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    refresh();
}

Storage::~Storage()
{
    stop();
    m_pool.waitForDone();
}

void Storage::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    Q_EMIT activeChanged();
    if (active)
        measure();
    else if (!m_emptying)
        stop();
}

QString Storage::summary() const
{
    return m_space.total == 0 ? QString()
                              : u"%1 of %2"_s.arg(StorageLogic::sizeText(m_space.used()),
                                                  StorageLogic::sizeText(m_space.total));
}

QString Storage::usedText() const
{
    return m_space.total == 0 ? QString() : summary() + u" used"_s;
}

QString Storage::availableText() const
{
    return m_space.total == 0 ? QString() : StorageLogic::sizeText(m_space.available) + u" available"_s;
}

bool Storage::almostFull() const
{
    // An update of the desktop or a browser takes about 1 GB while it is
    // installed. On a small disk a tenth of it.
    return m_space.total > 0 && m_space.available < std::min(m_space.total / 10, 2'000'000'000ULL);
}

double Storage::fullness() const
{
    return m_space.total == 0 ? 0 : double(m_space.used()) / double(m_space.total);
}

QVariantList Storage::parts() const
{
    QVariantList parts;
    const auto add = [&](const QString &id, bool known, qulonglong bytes) {
        parts.append(QVariantMap{{u"id"_s, id},
                                 {u"known"_s, known},
                                 {u"bytes"_s, bytes},
                                 {u"text"_s, known ? StorageLogic::sizeText(bytes) : QString()},
                                 {u"share"_s, m_space.total == 0 ? 0 : double(bytes) / double(m_space.total)}});
    };
    qulonglong counted = 0;
    bool all = true;
    for (const QString &id : order) {
        const auto size = m_sizes.constFind(id);
        const bool known = size != m_sizes.cend();
        // Files may have come and gone while they were counted.
        const qulonglong bytes = known ? std::min(*size, m_space.used() - counted) : 0;
        counted += bytes;
        all = all && known;
        add(id, known, bytes);
    }
    // The rest, which is not the system's own until all is counted.
    add(u"system"_s, all && m_space.total > 0, m_space.used() - counted);
    return parts;
}

void Storage::refresh()
{
    m_space = StoragePlaces::current().space(StoragePlaces::current().root);
    Q_EMIT changed();
}

void Storage::stop()
{
    ++m_run;
    if (m_measuring) {
        m_measuring = false;
        Q_EMIT measuringChanged();
    }
}

void Storage::measure()
{
    if (m_emptying)
        return;
    stop();
    refresh();
    m_measuring = true;
    Q_EMIT measuringChanged();
    m_pool.start([this, places = StoragePlaces::current(), run = m_run.load()] { count(places, run); });
}

// In the thread: this lives until it has ended.
void Storage::count(const StoragePlaces &places, int run)
{
    QElapsedTimer timer;
    timer.start();
    const std::function<bool()> stopped = [this, run] { return m_run != run; };
    const auto say = [&](const QString &id, qulonglong bytes) {
        if (stopped())
            return;
        QMetaObject::invokeMethod(this, [this, run, id, bytes, ms = timer.elapsed()] {
            if (m_run != run)
                return;
            qCDebug(lcSettings).noquote() << "storage:" << id << StorageLogic::sizeText(bytes) << "after" << ms << "ms";
            m_sizes.insert(id, bytes);
            Q_EMIT changed();
        }, Qt::QueuedConnection);
    };
    StorageLogic::Counter counter(places.root, stopped);
    // The quick ones first.
    say(u"packages"_s, counter.countFiles(places.packages));
    say(u"bin"_s, counter.countFiles(places.bin));
    say(u"apps"_s, countApps(places, counter, stopped));
    say(u"files"_s, counter.count(places.home, QStringList(places.programs) << places.bin));
    QMetaObject::invokeMethod(this, [this, run] {
        if (m_run != run)
            return;
        m_measuring = false;
        Q_EMIT measuringChanged();
    }, Qt::QueuedConnection);
}

qulonglong Storage::countApps(const StoragePlaces &places, StorageLogic::Counter &counter,
                              const std::function<bool()> &stopped)
{
    qulonglong size = 0;
    for (const QString &folder : places.programs)
        size += counter.count(folder);
    const QStringList apps = StorageLogic::shownApps(places.applications);
    if (apps.isEmpty() || stopped())
        return size;
    const QSet<QString> owners = StorageLogic::owners(
        outputOf(places.dpkgQuery, QStringList{u"--search"_s, u"--"_s} + apps, stopped));
    if (owners.isEmpty() || stopped())
        return size;
    return size + StorageLogic::packagesSize(
        outputOf(places.dpkgQuery, {u"--show"_s, u"--showformat="_s + QLatin1StringView(StorageLogic::packageFormat)},
                 stopped), owners);
}

void Storage::emptyBin()
{
    if (m_emptying)
        return;
    stop();
    m_emptying = true;
    Q_EMIT emptyingChanged();
    m_pool.start([this, bin = StoragePlaces::current().bin] {
        QString problem;
        const bool done = StorageLogic::emptyBin(bin, problem);
        QMetaObject::invokeMethod(this, [this, done, problem] {
            m_emptying = false;
            Q_EMIT emptyingChanged();
            if (done) {
                qCDebug(lcSettings) << "storage: emptied the Bin";
                m_sizes.insert(u"bin"_s, 0);
            } else {
                qCWarning(lcSettings).noquote() << "storage: the Bin is not empty:" << problem;
                Q_EMIT failed(u"bin"_s, problem);
            }
            refresh();
            if (m_active)
                measure();
        }, Qt::QueuedConnection);
    });
}

void Storage::openFiles()
{
    const QString manager = StoragePlaces::current().fileManager();
    if (manager.isEmpty()) {
        Q_EMIT failed(u"files"_s, u"There is no file manager on this computer."_s);
        return;
    }
    AppLauncher::launch(this, manager, {QUrl::fromLocalFile(StoragePlaces::current().home).toString()},
                        [this](const QString &problem) { Q_EMIT failed(u"files"_s, problem); });
}

void Storage::openApps()
{
    AppLauncher::launch(this, u"org.mfruitos.Store.desktop"_s, {},
                        [this](const QString &problem) { Q_EMIT failed(u"apps"_s, problem); });
}
