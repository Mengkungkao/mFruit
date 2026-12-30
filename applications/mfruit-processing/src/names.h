// Fills in the Directory: the installed apps from mfruitos-core
// (org.mfruitos.Core1.Apps on the session bus), the descriptions of units from
// the computer's systemd and the person's, and the people from the computer's
// list. It asks when it starts, when the apps change, and once for each unit
// or app that turns up later. Without an answer the names stay plain ones.
#pragma once

#include "directory.h"

#include <QDBusConnection>
#include <QObject>
#include <QSet>
#include <QVariantMap>

class Names : public QObject
{
    Q_OBJECT

public:
    explicit Names(int me, QObject *parent = nullptr);

    const Directory &directory() const { return m_directory; }
    void start();
    // These ran, and were not in the directory.
    void lookUp(const QSet<QString> &systemUnits, const QSet<QString> &personalUnits, const QSet<QString> &apps);

private Q_SLOTS:
    void askForApps();

private:
    void askForUnits(bool personal);
    void askForApp(const QString &id);
    void setApp(const QVariantMap &app);

    Directory m_directory;
    // What was asked for, and is not asked for again.
    QSet<QString> m_askedSystem;
    QSet<QString> m_askedPersonal;
    QSet<QString> m_askedApps;
};
