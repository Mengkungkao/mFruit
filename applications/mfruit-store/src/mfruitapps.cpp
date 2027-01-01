#include "mfruitapps.h"

#include "logging.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include <utility>

using namespace Qt::StringLiterals;

namespace {
QString ownProgram = u"/usr/bin/mfruit-app"_s;

// The manifest's permissions, in words (platform/api/manifest.schema.json).
QStringList usesOf(const QJsonObject &app)
{
    static const QHash<QString, QString> words{
        {u"network"_s, u"The internet and your network"_s}, {u"bluetooth"_s, u"Bluetooth"_s},
        {u"camera"_s, u"The camera"_s},                     {u"microphone"_s, u"The microphone"_s},
        {u"gpio"_s, u"The 40-pin header"_s},                {u"usb-serial"_s, u"Boards connected by USB"_s},
        {u"files"_s, u"Your files"_s},
    };
    QStringList uses;
    const QJsonArray permissions = app["permissions"_L1].toArray();
    for (const QJsonValue &permission : permissions)
        uses << words.value(permission.toString(), permission.toString());
    if (const qsizetype ports = app["ports"_L1].toArray().size(); ports > 0)
        uses << (ports == 1 ? u"1 network port"_s : u"%1 network ports"_s.arg(ports));
    return uses;
}
} // namespace

MFruitApps::~MFruitApps()
{
    if (m_process != nullptr) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

bool MFruitApps::there()
{
    return QFileInfo(ownProgram).isExecutable();
}

QString MFruitApps::program()
{
    return ownProgram;
}

void MFruitApps::setProgram(const QString &path)
{
    ownProgram = path;
}

void MFruitApps::refresh(bool online)
{
    if (!there())
        return;
    if (m_process != nullptr) {
        m_again = true;
        m_againOnline |= online;
        return;
    }
    m_process = new QProcess(this);
    m_process->setStandardInputFile(QProcess::nullDevice());
    const auto end = [this](bool good) {
        const QByteArray said = m_process->readAllStandardOutput();
        m_process->deleteLater();
        m_process = nullptr;
        if (good)
            take(said);
        else
            qCWarning(lcStore) << "mfruit-app does not list its apps";
        // Only the last answer counts: an earlier one may be from before what
        // it was asked again for.
        if (std::exchange(m_again, false))
            refresh(std::exchange(m_againOnline, false));
        else
            Q_EMIT refreshed();
    };
    connect(m_process, &QProcess::finished, this,
            [end](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit && code == 0); });
    connect(m_process, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(false);
    });
    QStringList arguments{u"available"_s, u"--json"_s};
    if (!online)
        arguments << u"--offline"_s;
    m_process->start(ownProgram, arguments);
}

void MFruitApps::take(const QByteArray &json)
{
    const QJsonObject all = QJsonDocument::fromJson(json).object();
    if (const QString problem = all["problem"_L1].toString(); !problem.isEmpty())
        qCDebug(lcStore).noquote() << "mFruit apps:" << problem;
    m_apps.clear();
    m_about.clear();
    const QJsonArray list = all["apps"_L1].toArray();
    for (const QJsonValue &value : list) {
        const QJsonObject one = value.toObject();
        const QString id = one["id"_L1].toString();
        const App about{one["version"_L1].toString(), one["installed"_L1].toString(), one["update"_L1].toBool(),
                        one["size"_L1].toInteger(), one["before"_L1].toString()};
        if (id.isEmpty() || (about.installed.isEmpty() && !one["unfit"_L1].toString().isEmpty()))
            continue;
        StoreApp app;
        app.id = id;
        app.package = prefix + id;
        app.origin = origin;
        app.name = one["name"_L1].toString();
        app.summary = one["description"_L1].toString();
        app.desktopId = id + u".desktop"_s;
        app.iconFile = one["icon"_L1].toString();
        app.uses = usesOf(one);
        if (id.startsWith(ours)) {
            app.developer = u"mFruit"_s;
            app.categories << category;
        }
        // The manifest's categories are the Store's, but for this one.
        const QString of = one["category"_L1].toString();
        app.categories << (of == "utilities"_L1 ? u"tools"_s : of);
        app.index();
        m_apps << app;
        m_about.insert(id, about);
    }
    qCDebug(lcStore) << "mFruit apps:" << m_apps.size();
}

QSet<QString> MFruitApps::installed() const
{
    QSet<QString> packages;
    for (auto it = m_about.cbegin(); it != m_about.cend(); ++it) {
        if (!it->installed.isEmpty())
            packages << prefix + it.key();
    }
    return packages;
}

QSet<QString> MFruitApps::updates() const
{
    QSet<QString> packages;
    for (auto it = m_about.cbegin(); it != m_about.cend(); ++it) {
        if (it->update)
            packages << prefix + it.key();
    }
    return packages;
}
