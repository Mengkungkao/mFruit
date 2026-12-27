// For the tests: a stand-in for PackageKit on MockBus' private bus, in this
// process, which installs nothing: transactions (MockTransactions) that get
// the lists, list the updates a test gives it, simulate installing them, and
// install them, at once or step by step as the test says.
#pragma once

#include "mocktransactions.h"

#include <QTemporaryDir>

class MockPackageKit : public MockTransactions
{
    Q_OBJECT

public:
    using MockTransactions::MockTransactions;

    // The files SoftwareUpdates reads, in a folder of the tests' own. Call
    // it before anything makes one, with or without the stand-in.
    static void isolate();
    // The system says a restart is needed, or not; the daily check's count,
    // or none (-1); and Settings' own note removed.
    Q_INVOKABLE static void setFiles(bool rebootRequired, int count);

    // No updates, no calls, nothing that fails or waits.
    Q_INVOKABLE void reset();

    // An update there is: its new version, what it is, and PackageKit's info
    // (5 normal, 8 security, 9 held back).
    Q_INVOKABLE void addUpdate(const QString &name, const QString &version, const QString &summary, uint info = 5);
    // What installing them does besides: "install" or "remove" another.
    Q_INVOKABLE void addConsequence(const QString &what, const QString &name, const QString &version = {});
    Q_INVOKABLE void setDownloadSize(double bytes) { m_downloadSize = qulonglong(bytes); }

    // An installation started by someone else, that waits for step() and
    // finish().
    Q_INVOKABLE void startForeign();

    // calls() has "RefreshCache", "GetUpdates", "simulate a b" for
    // UpdatePackages when it only simulates, "UpdatePackages a b". The flags
    // UpdatePackages had:
    Q_INVOKABLE double flags() const { return double(m_flags); }

protected:
    QString called(const QDBusMessage &message, QVariantMap &properties, QString &call) override;
    void work(const QString &path, const QString &method) override;

private:
    QList<Package> m_updates;
    QList<Package> m_consequences;
    qulonglong m_downloadSize = 0;
    qulonglong m_flags = 0;
};
