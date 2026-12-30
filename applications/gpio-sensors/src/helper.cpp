#include "helper.h"
#include "logging.h"

#include <QJsonDocument>

using namespace Qt::StringLiterals;

QStringList Helper::command{u"/usr/bin/python3"_s, u"-I"_s, u"/usr/share/mfruit-gpio/helper.py"_s};

Helper::~Helper()
{
    stop();
}

void Helper::start()
{
    if (m_process != nullptr)
        return;
    m_process = new QProcess(this);
    // What Python complains about goes to the journal with the rest.
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Helper::read);
    const auto gone = [this](const QString &why) {
        QProcess *process = std::exchange(m_process, nullptr);
        process->disconnect(this);
        process->deleteLater();
        qCWarning(lcGpio).noquote() << "the helper ended:" << why;
        Q_EMIT ended(why);
    };
    connect(m_process, &QProcess::finished, this, [this, gone](int code, QProcess::ExitStatus status) {
        read();
        m_exitCode = code;
        gone(status == QProcess::CrashExit ? u"it crashed"_s : u"it ended with %1"_s.arg(code));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, gone](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            gone(m_process->errorString());
    });
    m_process->start(command.first(), command.sliced(1));
}

void Helper::stop()
{
    if (m_process == nullptr)
        return;
    QProcess *process = std::exchange(m_process, nullptr);
    process->disconnect(this);
    process->closeWriteChannel();
    if (process->state() != QProcess::NotRunning && !process->waitForFinished(3000)) {
        qCWarning(lcGpio) << "the helper does not end by itself";
        process->terminate();
        if (!process->waitForFinished(2000)) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
    m_exitCode = process->exitCode();
    delete process;
}

void Helper::tell(const QJsonObject &line)
{
    if (m_process == nullptr)
        return;
    const QByteArray text = QJsonDocument(line).toJson(QJsonDocument::Compact);
    qCDebug(lcGpio).noquote() << "tells" << text;
    m_process->write(text + '\n');
}

void Helper::read()
{
    while (m_process != nullptr && m_process->canReadLine()) {
        const QByteArray line = m_process->readLine();
        // Not how a sensor is held, thirty times a second.
        if (!line.startsWith(R"({"event": "motion")"))
            qCDebug(lcGpio).noquote() << "hears" << line.trimmed().left(300);
        const QJsonObject event = QJsonDocument::fromJson(line).object();
        if (event.isEmpty())
            qCWarning(lcGpio).noquote() << "the helper said" << line.trimmed();
        else
            Q_EMIT said(event);
    }
}
