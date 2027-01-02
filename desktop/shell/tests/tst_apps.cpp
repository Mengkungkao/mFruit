// Apps: reading .desktop files, Exec, the desktops an app is for, systemd
// unit names, and finding the app a window belongs to.
#include "apps.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestApps : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    QTemporaryDir m_system;
    QTemporaryDir m_os;

    static void write(const QString &path, const QByteArray &contents)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_home.path().toUtf8());
        qputenv("XDG_DATA_DIRS", m_system.path().toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        qputenv("MFRUIT_OS_APPLICATIONS", (m_os.path() + u"/applications"_s).toUtf8());
        const QString sys = m_system.path() + u"/applications/"_s;
        write(sys + u"org.thonny.Thonny.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Thonny\nExec=thonny %F\nIcon=thonny\nStartupWMClass=Thonny\n");
        write(sys + u"lxterminal.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Terminal\nExec=lxterminal\nIcon=lxterminal\n"
              "Categories=GTK;System;TerminalEmulator;\n");
        write(sys + u"kde/konsole.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Konsole\nExec=konsole\nOnlyShowIn=KDE;\n");
        write(sys + u"missing.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Missing\nExec=missing\nTryExec=/nonexistent/missing\n");
        write(sys + u"htop.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Htop\nExec=htop\nTerminal=true\n");
        write(sys + u"org.example.Top3.13.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Top 3.13\nExec=top3\nTerminal=true\n");
        write(sys + u"python-app.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Py\nExec=python3 /usr/bin/py-app\n");
        write(sys + u"hidden.desktop"_s, "[Desktop Entry]\nType=Application\nName=Old\nExec=old\n");
        // The person's own copy hides the system's.
        write(m_home.path() + u"/applications/hidden.desktop"_s, "[Desktop Entry]\nType=Application\nHidden=true\n");
        // mFruit OS's copy hides the system's, as for PCManFM's Desktop
        // Preferences; the person's own copy wins over mFruit OS's.
        write(sys + u"pcmanfm-desktop-pref.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Desktop Preferences\nExec=pcmanfm --desktop-pref\n");
        write(m_os.path() + u"/applications/pcmanfm-desktop-pref.desktop"_s,
              "[Desktop Entry]\nType=Application\nHidden=true\n");
        write(sys + u"wanted.desktop"_s, "[Desktop Entry]\nType=Application\nName=Wanted\nExec=wanted\n");
        write(m_os.path() + u"/applications/wanted.desktop"_s, "[Desktop Entry]\nType=Application\nHidden=true\n");
        write(m_home.path() + u"/applications/wanted.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Mine\nExec=wanted\n");
    }

    void osApplicationsDir()
    {
        QCOMPARE(Apps::osApplicationsDir(), m_os.path() + u"/applications"_s);
        qunsetenv("MFRUIT_OS_APPLICATIONS");
        QCOMPARE(Apps::osApplicationsDir(), u"/usr/share/mfruitos/applications"_s);
        qputenv("MFRUIT_OS_APPLICATIONS", (m_os.path() + u"/applications"_s).toUtf8());
    }

    void unescape()
    {
        QCOMPARE(Apps::unescape(u"a\\sb\\nc\\\\d\\x"_s), u"a b\nc\\d\\x"_s);
        QCOMPARE(Apps::splitList(u"Utility;Development\\;Tools;;"_s), (QStringList{u"Utility"_s, u"Development;Tools"_s}));
    }

    void parseLocalised()
    {
        const QByteArray contents = "# comment\n[Desktop Entry]\nType=Application\nName=Files\nName[de]=Dateien\n"
                                    "Name[de_AT]=Dateien AT\nKeywords=folder;\nKeywords[de]=Ordner;\n"
                                    "[Desktop Action New]\nName=New window\n";
        DesktopEntry e = Apps::parse(u"/x.desktop"_s, u"x.desktop"_s, contents, {u"de_DE"_s, u"de"_s});
        QCOMPARE(e.name, u"Dateien"_s);
        QCOMPARE(e.keywords, QStringList{u"Ordner"_s});
        QVERIFY(e.application);
        e = Apps::parse(u"/x.desktop"_s, u"x.desktop"_s, contents, {});
        QCOMPARE(e.name, u"Files"_s); // an action's Name does not count
    }

    void exec_data()
    {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QStringList>("args");
        QTest::newRow("files dropped") << u"thonny %F"_s << QStringList{u"thonny"_s};
        QTest::newRow("url dropped") << u"chromium %U --flag"_s << QStringList{u"chromium"_s, u"--flag"_s};
        QTest::newRow("quotes") << u"sh -c \"echo \\\"hi\\\" \\$HOME\""_s
                                << QStringList{u"sh"_s, u"-c"_s, u"echo \"hi\" $HOME"_s};
        QTest::newRow("icon") << u"app %i"_s << QStringList{u"app"_s, u"--icon"_s, u"app-icon"_s};
        QTest::newRow("name and percent") << u"app --title=%c 100%%"_s
                                          << QStringList{u"app"_s, u"--title=App"_s, u"100%"_s};
        QTest::newRow("spaces") << u"  app   a  "_s << QStringList{u"app"_s, u"a"_s};
    }

    void exec()
    {
        QFETCH(QString, exec);
        QFETCH(QStringList, args);
        DesktopEntry e;
        e.exec = exec;
        e.name = u"App"_s;
        e.icon = u"app-icon"_s;
        QCOMPARE(Apps::execArguments(e), args);
    }

    void showsIn()
    {
        DesktopEntry e;
        QVERIFY(Apps::showsIn(e, {u"mFruit"_s}));
        e.onlyShowIn = {u"KDE"_s};
        QVERIFY(!Apps::showsIn(e, {u"mFruit"_s, u"wlroots"_s}));
        e.onlyShowIn = {u"wlroots"_s};
        QVERIFY(Apps::showsIn(e, {u"mFruit"_s, u"wlroots"_s}));
        e.onlyShowIn = {};
        e.notShowIn = {u"mFruit"_s};
        QVERIFY(!Apps::showsIn(e, {u"mFruit"_s}));
    }

    void unitNames()
    {
        QCOMPARE(Apps::escapeUnitName(u"org.thonny.Thonny"_s), u"org.thonny.Thonny"_s);
        QCOMPARE(Apps::escapeUnitName(u"chromium-browser"_s), u"chromium\\x2dbrowser"_s);
        QCOMPARE(Apps::escapeUnitName(u".hidden app"_s), u"\\x2ehidden\\x20app"_s);
    }

    void scopeCommand()
    {
        // With no systemd user manager there is no scope: the app starts
        // as it is.
        qputenv("XDG_RUNTIME_DIR", m_home.path().toUtf8());
        QCOMPARE(Apps::scopeCommand(u"a.desktop"_s, u"1f"_s), QStringList());
        // With one, a scope named as the XDG convention says.
        QDir(m_home.path()).mkpath(u"systemd"_s);
        write(m_home.path() + u"/systemd/private"_s, "");
        const QStringList command = Apps::scopeCommand(u"chromium-browser.desktop"_s, u"1f"_s);
        if (QStandardPaths::findExecutable(u"systemd-run"_s).isEmpty())
            QSKIP("no systemd-run here");
        QCOMPARE(command.first(), u"systemd-run"_s);
        QVERIFY(command.contains(u"--scope"_s));
        QVERIFY(command.contains(u"--unit=app-mfruit-chromium\\x2dbrowser-1f.scope"_s));
        QCOMPARE(command.last(), u"--"_s);
    }

    void appEnvironment()
    {
        QProcessEnvironment shell;
        shell.insert(u"QT_QPA_PLATFORM"_s, u"wayland"_s);
        shell.insert(u"MFRUIT_SESSION_QT_QPA_PLATFORM"_s, QString());
        shell.insert(u"MFRUIT_SESSION_QT_QPA_PLATFORMTHEME"_s, u"gtk3"_s);
        shell.insert(u"HOME"_s, u"/home/a"_s);
        shell.insert(u"RUNTIME_DIRECTORY"_s, u"/run/user/1000/mfruit-shell"_s);
        const QProcessEnvironment app = Apps::appEnvironment(shell);
        QVERIFY(!app.contains(u"QT_QPA_PLATFORM"_s)); // was not set for the session
        QCOMPARE(app.value(u"QT_QPA_PLATFORMTHEME"_s), u"gtk3"_s);
        QCOMPARE(app.value(u"HOME"_s), u"/home/a"_s);
        QVERIFY(!app.contains(u"MFRUIT_SESSION_QT_QPA_PLATFORMTHEME"_s));
        QVERIFY(!app.contains(u"RUNTIME_DIRECTORY"_s)); // the shell's service's own
    }

    void terminalApps()
    {
        QTemporaryDir home;
        QProcessEnvironment shell;
        shell.insert(u"HOME"_s, home.path());
        shell.insert(u"MFRUIT_SHELL_DIR"_s, u"/opt/shell"_s);
        DesktopEntry app;
        app.id = u"geany.desktop"_s;
        // Not in a terminal: nothing changes.
        QProcessEnvironment env = Apps::launchEnvironment(shell, app, false);
        QVERIFY(!env.contains(u"XENVIRONMENT"_s));
        QVERIFY(!env.contains(u"RESOURCE_NAME"_s));
        app.exec = u"geany %F"_s;
        QCOMPARE(Apps::launchArguments(app), QStringList{u"geany"_s});

        // In a terminal: its window opens with the app's name as its title,
        // and it has the colours of light or dark.
        app.id = u"htop.desktop"_s;
        app.terminal = true;
        app.name = u"Processing"_s;
        app.exec = u"/usr/bin/htop --tree"_s;
        QCOMPARE(Apps::launchArguments(app),
                 (QStringList{u"x-terminal-emulator"_s, u"-T"_s, u"Processing"_s, u"-e"_s, u"/usr/bin/htop"_s, u"--tree"_s}));
        env = Apps::launchEnvironment(shell, app, false);
        QCOMPARE(env.value(u"XENVIRONMENT"_s), u"/opt/shell/terminal-light.xresources"_s);
        // The terminal asks for its colours under the program's name, so one
        // can have colours of its own there.
        QCOMPARE(env.value(u"RESOURCE_NAME"_s), u"htop"_s);
        app.exec.clear();
        QCOMPARE(Apps::launchArguments(app), QStringList());
        QVERIFY(!Apps::launchEnvironment(shell, app, false).contains(u"RESOURCE_NAME"_s));
        env = Apps::launchEnvironment(shell, app, true);
        QCOMPARE(env.value(u"XENVIRONMENT"_s), u"/opt/shell/terminal-dark.xresources"_s);

        // A terminal itself has the colours too.
        DesktopEntry terminal;
        terminal.id = u"zutty.desktop"_s;
        terminal.categories = {u"System"_s, u"TerminalEmulator"_s};
        env = Apps::launchEnvironment(shell, terminal, true);
        QCOMPARE(env.value(u"XENVIRONMENT"_s), u"/opt/shell/terminal-dark.xresources"_s);
        QVERIFY(!env.contains(u"RESOURCE_NAME"_s));

        // The person's own X resources win.
        shell.insert(u"XENVIRONMENT"_s, u"/home/a/colours"_s);
        QCOMPARE(Apps::launchEnvironment(shell, terminal, true).value(u"XENVIRONMENT"_s), u"/home/a/colours"_s);
        shell.remove(u"XENVIRONMENT"_s);
        write(home.path() + u"/.Xdefaults"_s, "Zutty.bg: #000\n");
        QVERIFY(!Apps::launchEnvironment(shell, terminal, true).contains(u"XENVIRONMENT"_s));

        // Installed, where the shell's own files are.
        shell = QProcessEnvironment();
        QCOMPARE(Apps::launchEnvironment(shell, terminal, false).value(u"XENVIRONMENT"_s),
                 u"/usr/share/mfruitos-shell/terminal-light.xresources"_s);
    }

    // With another accent than orange, a terminal has the same colours with
    // that accent for the cursor and Processing's chosen line.
    void terminalsTakeTheAccent()
    {
        QTemporaryDir home;
        QTemporaryDir files;
        QTemporaryDir runtime;
        write(files.filePath(u"terminal-light.xresources"_s),
              "! The cursor.\n*bg: #ffffff\n*cr: #b94d00\n*color1: #e3291d\nhtop*color6: #b94d00\n");
        QProcessEnvironment shell;
        shell.insert(u"HOME"_s, home.path());
        shell.insert(u"XDG_RUNTIME_DIR"_s, runtime.path());
        shell.insert(u"MFRUIT_SHELL_DIR"_s, files.path());
        DesktopEntry terminal;
        terminal.id = u"zutty.desktop"_s;
        terminal.categories = {u"System"_s, u"TerminalEmulator"_s};
        const auto colours = [&](const QColor &accent) {
            return Apps::launchEnvironment(shell, terminal, false, accent).value(u"XENVIRONMENT"_s);
        };
        const QString plain = files.filePath(u"terminal-light.xresources"_s);

        QString path = colours(QColor(u"#1d68e6"_s));
        QVERIFY2(path.startsWith(runtime.path() + u'/'), qPrintable(path));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("! The cursor.\n*bg: #ffffff\n*cr: #1d68e6\n*color1: #e3291d\nhtop*color6: #1d68e6\n"));
        file.close();
        // Another accent has a file of its own: a terminal that is starting
        // reads the one it was given.
        QVERIFY(colours(QColor(u"#d61a5a"_s)) != path);
        QCOMPARE(colours(QColor(u"#1d68e6"_s)), path);
        // Orange, or none said, is the file as it is.
        QCOMPARE(colours(QColor(u"#b94d00"_s)), plain);
        QCOMPARE(colours(QColor()), plain);
        // Nowhere to write it: as it is, too.
        shell.insert(u"XDG_RUNTIME_DIR"_s, u"/nonexistent"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot write"_s));
        QCOMPARE(colours(QColor(u"#1d68e6"_s)), plain);
    }

    void findsInstalledApps()
    {
        Apps *apps = Apps::instance();
        QVERIFY(apps->find(u"org.thonny.Thonny.desktop"_s));
        QVERIFY(apps->find(u"lxterminal.desktop"_s));
        QVERIFY(!apps->find(u"kde-konsole.desktop"_s));  // for KDE only
        QVERIFY(!apps->find(u"missing.desktop"_s));      // TryExec fails
        QVERIFY(!apps->find(u"hidden.desktop"_s));       // hidden by the person's copy
        QVERIFY(!apps->find(u"pcmanfm-desktop-pref.desktop"_s)); // hidden by mFruit OS's copy
        QCOMPARE(apps->entry(u"wanted.desktop"_s).value(u"name"_s).toString(), u"Mine"_s); // the person's wins
        QCOMPARE(apps->entry(u"lxterminal.desktop"_s).value(u"name"_s).toString(), u"Terminal"_s);
    }

    void windowsFindTheirApp()
    {
        Apps *apps = Apps::instance();
        QCOMPARE(apps->idForAppId(u"org.thonny.Thonny"_s), u"org.thonny.Thonny.desktop"_s); // the ID
        QCOMPARE(apps->idForAppId(u"Thonny"_s), u"org.thonny.Thonny.desktop"_s);            // StartupWMClass
        QCOMPARE(apps->idForAppId(u"lxterminal"_s), u"lxterminal.desktop"_s);
        QCOMPARE(apps->idForAppId(u"LXTerminal"_s), u"lxterminal.desktop"_s);
        QCOMPARE(apps->idForAppId(u"python3"_s), QString()); // a launcher names no app
        QCOMPARE(apps->idForAppId(u"htop"_s), u"htop.desktop"_s);
        QCOMPARE(apps->idForAppId(u"konsole"_s), QString());
        // A Chromium window of an app in mFruit OS's own format.
        const QString page =
            u"chrome-__home_me_.local_share_mfruitos_apps_%1_versions_0.4.1_app_open.html-Default"_s;
        QCOMPARE(apps->idForAppId(page.arg(u"org.thonny.Thonny"_s)), u"org.thonny.Thonny.desktop"_s);
        QCOMPARE(apps->idForAppId(page.arg(u"org.example.None"_s)), QString());
        QCOMPARE(apps->idForAppId(QString()), QString());
    }

    void terminalWindowsFindTheirApp()
    {
        Apps *apps = Apps::instance();
        // A terminal's window with the title launch() gives it for an app is
        // the app's; one with any other title is the terminal's own.
        QCOMPARE(apps->appIdInTerminal(u"Lxterminal"_s, u"Htop"_s), u"htop"_s);
        QCOMPARE(apps->appIdInTerminal(u"lxterminal"_s, u"Top 3.13"_s), u"org.example.Top3.13"_s);
        QCOMPARE(apps->idForAppId(u"org.example.Top3.13"_s), u"org.example.Top3.13.desktop"_s);
        QCOMPARE(apps->appIdInTerminal(u"lxterminal"_s, u"me@pi: ~"_s), QString());
        QCOMPARE(apps->appIdInTerminal(u"lxterminal"_s, QString()), QString());
        // Not an app that runs in a terminal, or not a terminal's window.
        QCOMPARE(apps->appIdInTerminal(u"lxterminal"_s, u"Thonny"_s), QString());
        QCOMPARE(apps->appIdInTerminal(u"Thonny"_s, u"Htop"_s), QString());
        QCOMPARE(apps->appIdInTerminal(u"unknown"_s, u"Htop"_s), QString());
    }

    // What a file in ~/.config/autostart may say besides.
    void autostartKeys()
    {
        const DesktopEntry plain = Apps::parse(u"/x/a.desktop"_s, u"a.desktop"_s,
                                               "[Desktop Entry]\nType=Application\nName=A\nExec=a\n", {});
        QVERIFY(plain.opensAtLogin && !plain.added && plain.choice.isEmpty());
        const DesktopEntry off = Apps::parse(u"/x/a.desktop"_s, u"a.desktop"_s,
                                             "[Desktop Entry]\nType=Application\nName=A\nExec=a\n"
                                             "X-GNOME-Autostart-enabled=false\nX-mFruit-Added=true\n"
                                             "X-mFruit-Choice=off\n", {});
        QVERIFY(!off.opensAtLogin && off.added);
        QCOMPARE(off.choice, u"off"_s);
    }

    void canStart()
    {
        const Apps *apps = Apps::instance();
        const auto entry = [](const QByteArray &rest) {
            return Apps::parse(u"/x/a.desktop"_s, u"a.desktop"_s, "[Desktop Entry]\nType=Application\nName=A\n" + rest, {});
        };
        QVERIFY(apps->canStart(entry("Exec=sh -c true\n")));
        QVERIFY(apps->canStart(entry("Exec=/bin/sh\n")));
        QVERIFY(!apps->canStart(entry("Exec=/nonexistent/app --hidden\n")));
        QVERIFY(!apps->canStart(entry("Exec=no-such-program-at-all\n")));
        QVERIFY(!apps->canStart(entry("Exec=sh\nTryExec=/nonexistent/app\n")));
        QVERIFY(!apps->canStart(entry("Exec=sh\nOnlyShowIn=KDE;\n")));
        QVERIFY(!apps->canStart(entry("Exec=sh\nHidden=true\n")));
        QVERIFY(!apps->canStart(entry("Name=No Exec\n")));
    }

    void readsNewFiles()
    {
        Apps *apps = Apps::instance();
        QSignalSpy changed(apps, &Apps::changed);
        write(m_system.path() + u"/applications/geany.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Geany\nExec=geany\n");
        QVERIFY(changed.wait(5000));
        QVERIFY(apps->find(u"geany.desktop"_s));
    }
};

QTEST_GUILESS_MAIN(TestApps)
#include "tst_apps.moc"
