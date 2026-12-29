#include "piappssoftware.h"

#include "logging.h"
#include "piapps.h"

#include <QProcess>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace {
constexpr int tellMs = 100;
constexpr int keptLines = 300;

// What a terminal takes for colours and titles.
QString plain(QString text)
{
    static const QRegularExpression codes(u"\\x1b(\\[[0-9;?]*[ -/]*[@-~]|\\][^\\x07\\x1b]*(\\x07|\\x1b\\\\)|[()].|[=>78])"_s);
    return text.remove(codes).remove(QChar(7));
}
} // namespace

PiAppsSoftware::PiAppsSoftware(const QString &name, QObject *parent)
    : Software(parent)
    , m_name(name)
{
    m_tell.setSingleShot(true);
    m_tell.setInterval(tellMs);
    connect(&m_tell, &QTimer::timeout, this, &Software::outputChanged);
    look();
}

void PiAppsSoftware::look()
{
    if (busy())
        return;
    const QString status = PiApps::status(m_name);
    const bool unfinished = PiApps::unfinished(m_name);
    m_state = status == "installed"_L1 ? Installed : Available;
    // One that stopped halfway may have left something.
    m_removable = m_state == Installed || status == "corrupted"_L1 || unfinished;
    m_opens = m_state == Installed ? PiApps::desktopId(m_name) : QString();
    if (unfinished) {
        m_problem = u"%1 was being installed or removed when that was interrupted, as by a power cut. Do it again, "
                    "or remove it."_s.arg(m_name);
    }
    Q_EMIT changed();
}

void PiAppsSoftware::act(bool install)
{
    if (busy())
        return;
    m_installing = install;
    m_problem.clear();
    m_lines.clear();
    m_rest.clear();
    m_activity = Preparing;
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setStandardInputFile(QProcess::nullDevice());
    connect(m_process, &QProcess::readyRead, this, &PiAppsSoftware::read);
    connect(m_process, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus status) { ended(status == QProcess::NormalExit ? code : 1); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(1);
    });
    qCDebug(lcStore).noquote() << (install ? "installs" : "removes") << m_name << "from Pi-Apps";
    m_process->start(PiApps::script(), {install ? u"install"_s : u"remove"_s, m_name});
    Q_EMIT outputChanged();
    Q_EMIT changed();
}

void PiAppsSoftware::read()
{
    m_rest += m_process->readAll();
    qsizetype end = 0;
    while ((end = m_rest.indexOf('\n')) >= 0) {
        QByteArray line = m_rest.first(end);
        m_rest.remove(0, end + 1);
        while (line.endsWith('\r'))
            line.chop(1);
        // Progress is written over itself: what is last stays.
        said(plain(QString::fromUtf8(line.sliced(line.lastIndexOf('\r') + 1))));
    }
}

void PiAppsSoftware::said(const QString &line)
{
    const Activity before = m_activity;
    if (line == "::waiting"_L1) {
        m_activity = Waiting;
    } else if (line == "::running"_L1) {
        m_activity = m_installing ? Installing : Removing;
    } else if (!line.trimmed().isEmpty()) {
        m_lines << line;
        if (m_lines.size() > keptLines)
            m_lines.removeFirst();
        if (!m_tell.isActive())
            m_tell.start();
    }
    if (m_activity != before)
        Q_EMIT changed();
}

void PiAppsSoftware::cancel()
{
    // Its script waits, and has done nothing: ended() follows.
    if (canCancel() && m_process) {
        m_process->setProperty("cancelled", true);
        m_process->kill();
    }
}

void PiAppsSoftware::ended(int code)
{
    if (!m_process)
        return;
    read();
    if (!m_rest.isEmpty())
        said(plain(QString::fromUtf8(m_rest)));
    m_rest.clear();
    const bool cancelled = m_process->property("cancelled").toBool() || code == 3;
    m_process->deleteLater();
    m_process = nullptr;
    m_activity = None;
    if (code == 2) {
        m_problem = u"Pi-Apps does not have %1 any more."_s.arg(m_name);
    } else if (code != 0 && !cancelled) {
        m_problem = (m_installing ? u"%1 could not be installed. "_s : u"%1 could not be removed. "_s).arg(m_name)
                    + u"The end of what its script said is under Details. Pi-Apps does not officially support mFruit "
                      "OS, so some of its apps do not work."_s;
        qCWarning(lcStore).noquote() << "Pi-Apps:" << m_name << "failed:" << lastLine();
    }
    Q_EMIT outputChanged();
    look();
}

void PiAppsSoftware::fetch(QObject *parent, const std::function<void(bool)> &then)
{
    auto *process = new QProcess(parent);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setStandardInputFile(QProcess::nullDevice());
    const auto end = [process, then](bool done) {
        const QByteArray said = process->readAll();
        if (!done)
            qCWarning(lcStore).noquote() << "Pi-Apps could not be fetched:" << said.trimmed();
        process->deleteLater();
        then(done && said.contains("::changed"));
    };
    connect(process, &QProcess::finished, parent,
            [end](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit && code == 0); });
    connect(process, &QProcess::errorOccurred, parent, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(false);
    });
    process->start(PiApps::script(), {u"fetch"_s});
}
