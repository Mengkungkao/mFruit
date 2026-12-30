// For the tests: a stand-in for PackageKit in this process, which installs
// nothing: it says which versions there are, works out what a test told it
// an action does, and "installs" and removes in the tests' own dpkg file
// (TestCatalogue).
#pragma once

#include "mocktransactions.h"

class MockPackages : public MockTransactions
{
    Q_OBJECT

public:
    using MockTransactions::MockTransactions;

    // Nothing in the archives, nothing installed, no calls.
    Q_INVOKABLE void reset();

    // The archives have this version; after the next RefreshCache with
    // later.
    Q_INVOKABLE void addPackage(const QString &name, const QString &version, bool later = false);
    // It is installed, as if by apt in a terminal, or not ("").
    Q_INVOKABLE void setInstalled(const QString &name, const QString &version);
    Q_INVOKABLE QString installed(const QString &name) const;
    // What installing, updating ("InstallPackages", "UpdatePackages") or
    // removing ("RemovePackages") name does besides: "install" or "remove"
    // another.
    Q_INVOKABLE void addConsequence(const QString &method, const QString &name, const QString &what,
                                    const QString &other);
    // What GetUpdates lists besides, with PackageKit's number for it: 20 for one
    // that would go back to an older version, 13 for one that would be removed.
    Q_INVOKABLE void addListed(uint info, const QString &name, const QString &version)
    {
        m_listed << Listed{info, name, version};
    }
    Q_INVOKABLE void setDownloadSize(double bytes) { m_downloadSize = qulonglong(bytes); }

    // calls() has "Resolve vlc", "simulate InstallPackages vlc", and
    // "InstallPackages vlc 1:3.0-1". The flags of the last action, and the
    // two of RemovePackages, such as "deps" and "autoremove":
    Q_INVOKABLE double flags() const { return double(m_flags); }
    Q_INVOKABLE QStringList removeOptions() const { return m_removeOptions; }
    // The calls that change something.
    Q_INVOKABLE QStringList actions() const;

protected:
    QString called(const QDBusMessage &message, QVariantMap &properties, QString &call) override;
    void work(const QString &path, const QString &method) override;

private:
    struct Consequence
    {
        QString method;
        QString name;
        QString what;
        QString other;
    };

    QMap<QString, QString> m_archive;
    QMap<QString, QString> m_later;
    QList<Consequence> m_consequences;
    struct Listed
    {
        uint info;
        QString name;
        QString version;
    };
    QList<Listed> m_listed;
    qulonglong m_downloadSize = 0;
    qulonglong m_flags = 0;
    QStringList m_removeOptions;
    // What each transaction was asked: the names, and the method it is
    // simulating.
    QMap<QString, QStringList> m_asked;
    QMap<QString, QString> m_simulated;
};
