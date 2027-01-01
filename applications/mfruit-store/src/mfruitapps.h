// The apps in mFruit OS's own format (platform/apps), which mfruit-app installs
// for the person: those of mFruit OS's signed catalogue, and those that are
// installed. `mfruit-app available --json` lists them.
#pragma once

#include "appcatalogue.h"

#include <QHash>
#include <QObject>
#include <QSet>

class QProcess;

class MFruitApps : public QObject
{
    Q_OBJECT

public:
    // What StoreApp::origin says for them, what their package begins with
    // ("mfruit:org.mfruitos.Hello"; it is no package of the archives), and the
    // category of those that mFruit makes, whose IDs begin with ours.
    static constexpr QLatin1StringView origin{"mfruit"};
    static constexpr QLatin1StringView prefix{"mfruit:"};
    static constexpr QLatin1StringView category{"mfruit"};
    static constexpr QLatin1StringView ours{"org.mfruitos."};

    struct App
    {
        QString version;   // the catalogue's
        QString installed; // the one here, or ""
        bool update = false;
        qint64 size = 0; // to download, or 0
        QString before;  // the older version that is kept, or ""
    };

    using QObject::QObject;
    ~MFruitApps() override;

    static bool there();
    static QString program();

    // Asks again, for the catalogue on the web too or only for what is here;
    // refreshed() follows, if the program is there.
    void refresh(bool online);

    // By ID. Those for another computer are left out.
    const QList<StoreApp> &apps() const { return m_apps; }
    App app(const QString &id) const { return m_about.value(id); }
    // Packages, as above.
    QSet<QString> installed() const;
    QSet<QString> updates() const;

    // For tests: another program.
    static void setProgram(const QString &path);

Q_SIGNALS:
    void refreshed();

private:
    void take(const QByteArray &json);

    QList<StoreApp> m_apps;
    QHash<QString, App> m_about;
    QProcess *m_process = nullptr;
    // Asked for while it was asking.
    bool m_again = false;
    bool m_againOnline = false;
};
