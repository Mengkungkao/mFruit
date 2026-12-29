#include "mockpackages.h"

#include "testcatalogue.h"

using namespace Qt::StringLiterals;

void MockPackages::reset()
{
    resetTransactions();
    m_archive.clear();
    m_later.clear();
    m_consequences.clear();
    m_listed.clear();
    m_downloadSize = 0;
    m_flags = 0;
    m_removeOptions.clear();
    m_asked.clear();
    m_simulated.clear();
    TestCatalogue::setInstalled({});
}

void MockPackages::addPackage(const QString &name, const QString &version, bool later)
{
    (later ? m_later : m_archive)[name] = version;
}

void MockPackages::setInstalled(const QString &name, const QString &version)
{
    QHash<QString, QString> all = TestCatalogue::installed();
    if (version.isEmpty())
        all.remove(name);
    else
        all[name] = version;
    TestCatalogue::setInstalled(all);
}

QString MockPackages::installed(const QString &name) const
{
    return TestCatalogue::installed().value(name);
}

void MockPackages::addConsequence(const QString &method, const QString &name, const QString &what, const QString &other)
{
    m_consequences << Consequence{method, name, what, other};
}

QStringList MockPackages::actions() const
{
    QStringList actions;
    for (const QString &call : calls()) {
        if (!call.startsWith(u"Resolve"_s) && !call.startsWith(u"simulate"_s) && call != u"GetUpdates"_s)
            actions << call;
    }
    return actions;
}

QString MockPackages::called(const QDBusMessage &message, QVariantMap &properties, QString &call)
{
    static const QHash<QString, uint> roles{{u"Resolve"_s, 17u},
                                            {u"RefreshCache"_s, 13u},
                                            {u"GetUpdates"_s, 9u},
                                            {u"InstallPackages"_s, 11u},
                                            {u"UpdatePackages"_s, 22u},
                                            {u"RemovePackages"_s, 14u}};
    const QString member = message.member();
    if (!roles.contains(member))
        return {};
    properties.insert(u"Role"_s, roles.value(member));
    if (member == u"RefreshCache"_s || member == u"GetUpdates"_s)
        return member;
    const qulonglong flags = message.arguments().value(0).toULongLong();
    const QStringList ids = message.arguments().value(1).toStringList();
    QStringList names;
    for (const QString &id : ids)
        names << id.section(u';', 0, 0);
    m_asked[message.path()] = names;
    if (member == u"Resolve"_s) {
        call = member + u' ' + names.join(u' ');
        return member;
    }
    properties.insert(u"TransactionFlags"_s, flags);
    if (flags & 4) {
        m_simulated[message.path()] = member;
        call = u"simulate "_s + member + u' ' + names.join(u' ');
        return u"simulate"_s;
    }
    m_flags = flags;
    if (member == u"RemovePackages"_s) {
        m_removeOptions.clear();
        if (message.arguments().value(2).toBool())
            m_removeOptions << u"deps"_s;
        if (message.arguments().value(3).toBool())
            m_removeOptions << u"autoremove"_s;
    }
    call = member + u' ' + names.join(u' ') + u' ' + ids.value(0).section(u';', 1, 1);
    return member;
}

void MockPackages::work(const QString &path, const QString &method)
{
    const QStringList names = m_asked.take(path);
    if (method == u"RefreshCache"_s) {
        for (auto it = m_later.cbegin(); it != m_later.cend(); ++it)
            m_archive[it.key()] = it.value();
        m_later.clear();
        return;
    }
    if (method == u"GetUpdates"_s) {
        const QHash<QString, QString> all = TestCatalogue::installed();
        QStringList names = all.keys();
        names.sort();
        for (const QString &name : std::as_const(names)) {
            const QString there = m_archive.value(name);
            if (!there.isEmpty() && there != all.value(name))
                emitPackage(path, {5u, id(name, there), u"summary"_s});
        }
        for (const Listed &listed : std::as_const(m_listed))
            emitPackage(path, {listed.info, id(listed.name, listed.version), u"summary"_s});
        return;
    }
    if (method == u"Resolve"_s) {
        for (const QString &name : names) {
            const QString here = installed(name);
            const QString there = m_archive.value(name);
            if (!here.isEmpty())
                emitPackage(path, {1u, id(name, here), u"summary"_s});
            if (!there.isEmpty() && there != here)
                emitPackage(path, {2u, id(name, there), u"summary"_s});
        }
        return;
    }
    const bool simulated = method == u"simulate"_s;
    const QString what = simulated ? m_simulated.take(path) : method;
    const bool removing = what == u"RemovePackages"_s;
    if (simulated && !removing)
        setProperties(path, {{u"DownloadSizeRemaining"_s, m_downloadSize}});
    const auto change = [&](const QString &name, bool remove) {
        const QString version = remove ? installed(name) : m_archive.value(name, u"1"_s);
        emitPackage(path, {remove ? 13u : installed(name).isEmpty() ? 12u : 11u, id(name, version), u"summary"_s});
        if (!simulated)
            setInstalled(name, remove ? QString() : version);
    };
    for (const QString &name : names)
        change(name, removing);
    for (const Consequence &consequence : std::as_const(m_consequences)) {
        if (consequence.method == what && names.contains(consequence.name))
            change(consequence.other, consequence.what == u"remove"_s);
    }
    if (!simulated)
        emitManagerSignal(u"InstalledChanged"_s);
}
