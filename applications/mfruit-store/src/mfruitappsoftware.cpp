#include "mfruitappsoftware.h"

#include "logging.h"

#include <QProcess>

using namespace Qt::StringLiterals;

MFruitAppSoftware::MFruitAppSoftware(const QString &id, const QString &name, MFruitApps *source, QObject *parent)
    : Software(parent)
    , m_id(id)
    , m_name(name)
    , m_source(source)
    , m_about(source->app(id))
{
    connect(source, &MFruitApps::refreshed, this, [this] {
        // While it works, what is here is neither the old nor the new.
        if (m_process != nullptr)
            return;
        m_about = m_source->app(m_id);
        m_activity = None;
        Q_EMIT changed();
    });
}

void MFruitAppSoftware::act(Activity activity, const QString &failed, const QStringList &arguments)
{
    if (busy())
        return;
    m_activity = activity;
    m_failed = failed;
    m_problem.clear();
    m_cancelled = false;
    m_process = new QProcess(this);
    m_process->setStandardInputFile(QProcess::nullDevice());
    connect(m_process, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus status) { ended(status == QProcess::NormalExit && code == 0); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            ended(false);
    });
    qCDebug(lcStore).noquote() << "mfruit-app" << arguments.join(u' ');
    m_process->start(MFruitApps::program(), arguments);
    Q_EMIT changed();
}

void MFruitAppSoftware::goBack()
{
    if (!m_about.before.isEmpty())
        act(Installing, u"go back to version %1"_s.arg(m_about.before), {u"rollback"_s, m_id});
}

void MFruitAppSoftware::cancel()
{
    if (!canCancel())
        return;
    m_cancelled = true;
    m_process->terminate();
}

void MFruitAppSoftware::ended(bool good)
{
    if (m_process == nullptr)
        return;
    const QStringList said = QString::fromUtf8(m_process->readAllStandardError()).trimmed().split(u'\n');
    m_process->deleteLater();
    m_process = nullptr;
    if (!good && !m_cancelled) {
        QString why = said.constLast();
        if (why.startsWith("mfruit-app: "_L1))
            why.remove(0, 12);
        m_problem = u"%1 could not %2"_s.arg(m_name, m_failed)
                    + (why.isEmpty() ? u"."_s : u": "_s + why + (why.endsWith(u'.') ? u""_s : u"."_s));
        qCWarning(lcStore).noquote() << m_problem;
    }
    // It is busy until it is known what is installed now.
    if (MFruitApps::there()) {
        m_source->refresh(false);
    } else {
        m_activity = None;
        Q_EMIT changed();
    }
}
