#include "mockpackagekit.h"
#include "softwareupdates.h"

#include <QFile>

using namespace Qt::StringLiterals;

namespace {
const QTemporaryDir &folder()
{
    static const QTemporaryDir dir;
    return dir;
}

QString rebootRequired()
{
    return folder().filePath(u"reboot-required"_s);
}

QString countFile()
{
    return folder().filePath(u"updates"_s);
}

QString note()
{
    return folder().filePath(u"note"_s);
}

void put(const QString &path, const QByteArray &text)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size())
        qFatal("cannot write %s", qPrintable(path));
}
} // namespace

void MockPackageKit::isolate()
{
    SoftwareUpdates::setFiles(rebootRequired(), countFile(), note());
}

void MockPackageKit::setFiles(bool needed, int count)
{
    QFile::remove(rebootRequired());
    QFile::remove(countFile());
    QFile::remove(note());
    if (needed)
        put(rebootRequired(), "");
    if (count >= 0)
        put(countFile(), QByteArray::number(count) + '\n');
}

void MockPackageKit::reset()
{
    resetTransactions();
    m_updates.clear();
    m_consequences.clear();
    m_downloadSize = 0;
    m_flags = 0;
    setFiles(false, -1);
}

void MockPackageKit::addUpdate(const QString &name, const QString &version, const QString &summary, uint info)
{
    m_updates << Package{info, id(name, version), summary};
}

void MockPackageKit::addConsequence(const QString &what, const QString &name, const QString &version)
{
    m_consequences << Package{what == u"remove"_s ? 13u : 12u, id(name, version), u"Another package"_s};
}

QString MockPackageKit::called(const QDBusMessage &message, QVariantMap &properties, QString &call)
{
    const QString member = message.member();
    if (member == u"RefreshCache"_s || member == u"GetUpdates"_s) {
        properties.insert(u"Role"_s, member == u"GetUpdates"_s ? 9u : 13u);
        return member;
    }
    if (member != u"UpdatePackages"_s)
        return {};
    const qulonglong flags = message.arguments().value(0).toULongLong();
    const bool simulated = (flags & 4) != 0;
    if (!simulated)
        m_flags = flags;
    properties.insert(u"Role"_s, 22u);
    properties.insert(u"TransactionFlags"_s, flags);
    const QString method = simulated ? u"simulate"_s : member;
    call = method;
    const QStringList ids = message.arguments().value(1).toStringList();
    for (const QString &package : ids)
        call += u' ' + package.section(u';', 0, 0);
    return method;
}

void MockPackageKit::work(const QString &path, const QString &method)
{
    if (method == u"GetUpdates"_s) {
        // As the real one: how urgent an update is comes twice, the second
        // time in the upper half of the number.
        for (const Package &package : std::as_const(m_updates)) {
            const uint urgency = package.info == 9 ? 0 : package.info;
            emitPackage(path, {package.info | (urgency << 16), package.id, package.summary});
        }
    } else if (method == u"simulate"_s) {
        for (const Package &package : std::as_const(m_updates)) {
            if (package.info != 9)
                emitPackage(path, {11, package.id, package.summary});
        }
        for (const Package &package : std::as_const(m_consequences))
            emitPackage(path, package);
        setProperties(path, {{u"DownloadSizeRemaining"_s, m_downloadSize}});
    } else if (method == u"UpdatePackages"_s) {
        for (const Package &package : std::as_const(m_updates)) {
            if (package.info != 9)
                emitPackage(path, {18, package.id, package.summary});
        }
        m_updates.removeIf([](const Package &package) { return package.info != 9; });
        m_consequences.clear();
        m_downloadSize = 0;
    }
}

void MockPackageKit::startForeign()
{
    // One that only asks, and one that installs.
    addForeign(u"question"_s, u"GetUpdates"_s, {{u"Role"_s, 9u}, {u"TransactionFlags"_s, 0ull}}, false);
    addForeign(u"foreign"_s, u"UpdatePackages"_s,
               {{u"Role"_s, 22u},       {u"Status"_s, 9u},       {u"Percentage"_s, 40u},
                {u"AllowCancel"_s, false}, {u"TransactionFlags"_s, 2ull},
                {u"LastPackage"_s, QString()}, {u"DownloadSizeRemaining"_s, 0ull}},
               true);
}
