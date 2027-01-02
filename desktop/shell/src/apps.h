// The installed apps, from their .desktop files (the freedesktop.org Desktop
// Entry Specification), and starting them.
//
// Apps reads every .desktop file under applications/ in $XDG_DATA_HOME and
// $XDG_DATA_DIRS once, and again when one of those folders changes (the
// kernel tells it: nothing is polled). It finds the app a window belongs to
// from the window's app ID, and starts an app in a systemd scope of its own,
// outside the shell's service, so that the app keeps running when the shell
// stops or restarts.
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

struct DesktopEntry
{
    QString id;       // the desktop file ID, such as org.thonny.Thonny.desktop
    QString path;
    QString name;
    QString genericName;
    QString comment;
    QString icon;
    QString exec;
    QString tryExec;
    QString workingDirectory;
    QString startupWMClass;
    QStringList keywords;
    QStringList categories;
    QStringList onlyShowIn;
    QStringList notShowIn;
    bool terminal = false;
    bool noDisplay = false;
    bool hidden = false;
    bool application = false;
    // In ~/.config/autostart (StartupApps). Off in the way GNOME writes it:
    bool opensAtLogin = true;
    // Settings put it there, for an installed app with the same ID.
    bool added = false;
    // What the person last chose for it in Settings: "on", "off" or nothing.
    QString choice;
};

class Apps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Goes up by one each time the list of apps is read again.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // Dark Mode, for the colours of terminals started from here.
    Q_PROPERTY(bool dark MEMBER m_dark)
    // The accent colour, for the terminals' cursor.
    Q_PROPERTY(QColor accent MEMBER m_accent)

public:
    // The one list, shared by QML and the shell's models.
    static Apps *instance();
    static Apps *create(QQmlEngine *, QJSEngine *);

    int revision() const { return m_revision; }

    // The app with this desktop file ID, if it is installed and meant for
    // this desktop; null otherwise.
    const DesktopEntry *find(const QString &id) const;
    // The desktop file ID of the app a window with this app ID belongs to,
    // or an empty string.
    Q_INVOKABLE QString idForAppId(const QString &appId) const;
    // The app ID of the app that runs in this terminal window, or an empty
    // string: launch() has the terminal open it with the app's name as its
    // title. For a window that has just appeared: what runs in it may give it
    // another title later.
    QString appIdInTerminal(const QString &appId, const QString &title) const;
    // name, icon, comment and the rest, for QML; empty if not installed.
    Q_INVOKABLE QVariantMap entry(const QString &id) const;
    // Starts the app. Returns false if it is not installed or cannot start.
    Q_INVOKABLE bool launch(const QString &id);
    // Starts what this entry says, which need not be an installed app's own:
    // one of ~/.config/autostart may have other arguments.
    bool start(const DesktopEntry &entry);
    // Whether it is an app for this desktop whose program is there.
    bool canStart(const DesktopEntry &entry) const;
    // The apps a person sees: installed, meant for this desktop and not
    // NoDisplay, by name.
    QList<const DesktopEntry *> shown() const;

    // The rules of the Desktop Entry Specification, public for the tests.
    static DesktopEntry parse(const QString &path, const QString &id, const QByteArray &contents,
                              const QStringList &locales);
    static QString unescape(const QString &value);
    static QStringList splitList(const QString &value);
    // The program and its arguments from Exec, with the field codes
    // expanded for an app started with no files.
    static QStringList execArguments(const DesktopEntry &entry);
    // That, in a terminal for an app that runs in one. The window's title is
    // the app's name, which tells it from the terminal's own (labwc names a
    // window by its class, and Zutty's is always Zutty).
    static QStringList launchArguments(const DesktopEntry &entry);
    // Whether the app is meant for a desktop named in $XDG_CURRENT_DESKTOP.
    static bool showsIn(const DesktopEntry &entry, const QStringList &desktops);
    // The command that starts it: in a systemd scope when a systemd user
    // manager runs, as the start of the command line.
    static QStringList scopeCommand(const QString &id, const QString &random);
    static QString escapeUnitName(const QString &text);
    // The environment an app starts with: the shell's, with what its
    // launcher changed for the shell alone (QT_QPA_PLATFORM,
    // QT_QPA_PLATFORMTHEME) put back from MFRUIT_SESSION_*.
    static QProcessEnvironment appEnvironment(const QProcessEnvironment &shell);
    // That, and for terminals, and apps that run in one, the colours of light
    // or dark (XENVIRONMENT, an X resources file of the shell's), unless the
    // person has X resources of their own. RESOURCE_NAME is the program that
    // runs in the terminal, by which the file can give it others. An accent
    // other than the files' own (their cursor's colour) takes its place, in a
    // copy in $XDG_RUNTIME_DIR.
    static QProcessEnvironment launchEnvironment(const QProcessEnvironment &shell, const DesktopEntry &entry,
                                                 bool dark, const QColor &accent = {});
    static QStringList systemLocales();
    // mFruit OS's own menu entries, read after the person's and before the
    // system's: /usr/share/mfruitos/applications, or MFRUIT_OS_APPLICATIONS.
    static QString osApplicationsDir();

Q_SIGNALS:
    void changed();
    void launched(const QString &id);

private:
    explicit Apps(QObject *parent = nullptr);
    void scan();
    void watch();
    bool installed(const DesktopEntry &entry) const;

    QHash<QString, DesktopEntry> m_entries;
    // App IDs, StartupWMClass and program names, in lower case, to desktop
    // file IDs.
    QHash<QString, QString> m_byAppId;
    QStringList m_dirs;
    QStringList m_desktops;
    QFileSystemWatcher m_watcher;
    QTimer m_rescan;
    bool m_dark = false;
    QColor m_accent;
    int m_revision = 0;
};
