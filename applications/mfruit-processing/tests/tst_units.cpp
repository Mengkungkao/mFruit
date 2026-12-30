// Whose a process is, and which app, from its control group.
#include "units.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestUnits : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void findsTheUnit_data()
    {
        QTest::addColumn<QString>("group");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("cut");
        QTest::addColumn<int>("user");
        QTest::addColumn<bool>("personal");

        const auto row = [](const char *tag, const QString &group, const QString &name, const QString &cut, int user,
                            bool personal) { QTest::newRow(tag) << group << name << cut << user << personal; };
        const QString mine = u"/user.slice/user-1000.slice/user@1000.service"_s;
        row("service", u"/system.slice/ssh.service"_s, u"ssh.service"_s, u"/system.slice/ssh.service"_s, -1, false);
        row("group of its own", u"/system.slice/systemd-udevd.service/udev"_s, u"systemd-udevd.service"_s,
            u"/system.slice/systemd-udevd.service"_s, -1, false);
        row("slice in a slice", u"/system.slice/system-getty.slice/getty@tty1.service"_s, u"getty@tty1.service"_s,
            u"/system.slice/system-getty.slice/getty@tty1.service"_s, -1, false);
        row("systemd", u"/init.scope"_s, u"init.scope"_s, u"/init.scope"_s, -1, false);
        row("login", u"/user.slice/user-1000.slice/session-74.scope"_s, u"session-74.scope"_s,
            u"/user.slice/user-1000.slice/session-74.scope"_s, 1000, false);
        row("app", mine + u"/app.slice/app-mfruit-vlc-1f.scope"_s, u"app-mfruit-vlc-1f.scope"_s,
            mine + u"/app.slice/app-mfruit-vlc-1f.scope"_s, 1000, true);
        row("the person's service", mine + u"/session.slice/pipewire.service"_s, u"pipewire.service"_s,
            mine + u"/session.slice/pipewire.service"_s, 1000, true);
        row("the person's systemd", mine + u"/init.scope"_s, u"init.scope"_s, mine + u"/init.scope"_s, 1000, true);
        row("none", u"/"_s, QString(), QString(), -1, false);
        row("only a slice", u"/user.slice/user-1000.slice"_s, QString(), QString(), 1000, false);
        row("empty", QString(), QString(), QString(), -1, false);
        // A folder that a program made must not pass for its owner's app: the
        // person's systemd is where systemd puts it.
        row("made up", u"/system.slice/evil.service/user.slice/user-1000.slice/user@1000.service/app-x.scope"_s,
            u"evil.service"_s, u"/system.slice/evil.service"_s, -1, false);
    }
    void findsTheUnit()
    {
        QFETCH(QString, group);
        const Units::Unit unit = Units::unitOf(group);
        QTEST(unit.name, "name");
        QTEST(unit.group, "cut");
        QTEST(unit.user, "user");
        QTEST(unit.personal, "personal");
    }

    void namesTheApp_data()
    {
        QTest::addColumn<QString>("unit");
        QTest::addColumn<QStringList>("ids");

        const auto row = [](const char *tag, const QString &unit, const QStringList &ids) {
            QTest::newRow(tag) << unit << ids;
        };
        row("mfruitos-core", u"app-mfruit-org.thonny.Thonny@ab12cd34.service"_s,
            {u"org.thonny.Thonny.desktop"_s, u"mfruit.desktop"_s});
        row("the shell", u"app-mfruit-my\\x2dapp-1f2e3d.scope"_s,
            {u"my-app.desktop"_s, u"mfruit.desktop"_s, u"1f2e3d.desktop"_s});
        row("autostart", u"app-org.kde.kdeconnect.daemon@autostart.service"_s,
            {u"org.kde.kdeconnect.daemon.desktop"_s});
        row("GNOME", u"app-gnome-org.gnome.Maps-8321.scope"_s,
            {u"org.gnome.Maps.desktop"_s, u"gnome.desktop"_s, u"8321.desktop"_s});
        row("without a launcher", u"app-firefox-77.scope"_s, {u"firefox.desktop"_s, u"77.desktop"_s});
        row("D-Bus", u"dbus-:1.2-org.gnome.Calculator@0.service"_s, {u"org.gnome.Calculator.desktop"_s});
        row("service", u"pipewire.service"_s, {});
        row("login", u"session-3.scope"_s, {});
        row("nothing", QString(), {});
    }
    void namesTheApp()
    {
        QFETCH(QString, unit);
        QTEST(Units::appIds(unit), "ids");
    }
};

QTEST_GUILESS_MAIN(TestUnits)
#include "tst_units.moc"
