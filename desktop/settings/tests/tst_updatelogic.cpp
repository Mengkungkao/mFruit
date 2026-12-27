// The Software Update page's own decisions (updatelogic.h): what a package's
// identifier says, which updates want a restart, what PackageKit is doing,
// how much there is to download, and what an error means for the reader.
#include "updatelogic.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace packagelogic;
using namespace updatelogic;

class TestUpdateLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void identifiers()
    {
        const QString id = u"chromium;1:143.0.7499.40-1~deb13u1+rpt1;arm64;raspberrypi-trixie-main"_s;
        QCOMPARE(packageName(id), u"chromium"_s);
        // The epoch says nothing to a reader.
        QCOMPARE(packageVersion(id), u"143.0.7499.40-1~deb13u1+rpt1"_s);
        QCOMPARE(packageVersion(u"labwc;0.9.2-1+rpt1;arm64;x"_s), u"0.9.2-1+rpt1"_s);
        QCOMPARE(packageVersion(u"odd"_s), QString());
    }

    void restarts_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("restart");
        for (const char *name : {"linux-image-6.18.65+rpt-rpi-v8", "linux-image-rpi-v8", "raspi-firmware",
                                 "firmware-brcm80211", "rpi-eeprom", "bluez-firmware", "systemd", "libsystemd0",
                                 "udev", "libc6", "dbus", "dbus-broker", "labwc", "libwlroots-0.19", "greetd",
                                 "mfruitos-shell", "mfruitos-settings"})
            QTest::newRow(name) << QString::fromLatin1(name) << true;
        for (const char *name : {"chromium", "linux-libc-dev", "libc6-dev", "dbus-x11-doc", "thonny", "vim-tiny",
                                 "python3", "systemd-doc", "mfruitos-archive"})
            QTest::newRow(name) << QString::fromLatin1(name) << false;
    }

    void restarts()
    {
        QFETCH(QString, name);
        QTEST(wantsRestart(name), "restart");
    }

    void phases()
    {
        QCOMPARE(phaseOf(8), Phase::Downloading); // download
        for (const uint status : {6u, 9u, 10u, 11u, 16u}) // remove, install, update, clean-up, commit
            QCOMPARE(phaseOf(status), Phase::Installing);
        QCOMPARE(phaseOf(30), Phase::Waiting); // waiting for the lock
        // "Set-up" (2) is what a transaction says as it begins, before the lock.
        for (const uint status : {0u, 1u, 2u, 3u, 4u, 13u, 27u, 99u})
            QCOMPARE(phaseOf(status), Phase::Preparing);
    }

    void sizes()
    {
        QCOMPARE(sizeText(0), QString());
        QCOMPARE(sizeText(1), u"1 KB"_s);
        QCOMPARE(sizeText(512'300), u"512 KB"_s);
        QCOMPARE(sizeText(999'700), u"1 MB"_s);
        QCOMPARE(sizeText(84'400'000), u"84 MB"_s);
        QCOMPARE(sizeText(1'260'000'000), u"1.3 GB"_s);
    }

    void changesInOrder()
    {
        QList<Change> changes{{u"zlib1g"_s, u"2"_s, {}, Kind::Update},
                              {u"mfruitos-shell"_s, u"2"_s, {}, Kind::Update},
                              {u"Alacritty"_s, u"2"_s, {}, Kind::Install},
                              {u"mfruitos-core"_s, u"2"_s, {}, Kind::Update},
                              {u"bash"_s, u"2"_s, {}, Kind::Remove}};
        order(changes);
        QStringList names;
        for (const Change &change : std::as_const(changes))
            names << change.name;
        // mFruit OS's own first, then by name.
        QCOMPARE(names, QStringList({u"mfruitos-core"_s, u"mfruitos-shell"_s, u"Alacritty"_s, u"bash"_s,
                                     u"zlib1g"_s}));
    }

    void kinds()
    {
        QCOMPARE(kindOf(11), Kind::Update); // updating
        QCOMPARE(kindOf(20), Kind::Update); // downgrading
        QCOMPARE(kindOf(12), Kind::Install); // installing
        QCOMPARE(kindOf(13), Kind::Remove); // removing
        QCOMPARE(kindOf(15), Kind::Remove); // obsoleting
        for (const uint info : {0u, 9u, 18u, 23u}) // unknown, blocked, finished, untrusted
            QCOMPARE(kindOf(info), Kind::None);
        for (const uint info : {3u, 4u, 5u, 6u, 7u, 8u, 26u})
            QVERIFY(isUpdate(info));
        for (const uint info : {9u, 27u, 28u, 29u, 30u})
            QVERIFY(!isUpdate(info));
    }

    void problems_data()
    {
        QTest::addColumn<uint>("code");
        QTest::addColumn<QString>("details");
        QTest::addColumn<QString>("said");
        QTest::newRow("no network") << 2u << u"Cannot refresh cache whilst offline"_s << u"not connected"_s;
        QTest::newRow("sources") << 64u << u"E: Failed to fetch http://deb.debian.org/x"_s << u"could not be reached"_s;
        QTest::newRow("download") << 10u << u"404 Not Found"_s << u"could not be downloaded"_s;
        QTest::newRow("lock") << 26u << u"Could not get lock /var/lib/dpkg/lock"_s << u"Another program"_s;
        QTest::newRow("interrupted") << 26u
                                     << u"E: dpkg was interrupted, you must manually run 'dpkg --configure -a'"_s
                                     << u"sudo dpkg --configure -a"_s;
        QTest::newRow("space") << 46u << u"You don't have enough free space"_s << u"not enough free space"_s;
        QTest::newRow("not signed") << 50u << u"The following packages cannot be authenticated"_s << u"not signed"_s;
        QTest::newRow("not signed list") << 51u << QString() << u"not signed"_s;
        QTest::newRow("not allowed") << 48u << u"Failed to obtain authentication."_s << u"may not"_s;
        QTest::newRow("dependencies") << 13u << u"The following packages have unmet dependencies"_s
                                      << u"do not fit together"_s;
        QTest::newRow("removes an essential") << 20u << QString() << u"do not fit together"_s;
    }

    void problems()
    {
        QFETCH(uint, code);
        QFETCH(QString, details);
        QFETCH(QString, said);
        const QString text = problemText(code, details);
        QVERIFY2(text.contains(said), qPrintable(text));
        QVERIFY(text.endsWith(u'.'));
    }

    void lock_data()
    {
        QTest::addColumn<QString>("details");
        QTest::addColumn<bool>("held");
        // As apt 3.0.4 says it on the Pi.
        QTest::newRow("dpkg's") << u"E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 3121 "
                                   "(apt)\nE: Unable to acquire the dpkg frontend lock (/var/lib/dpkg/lock-frontend), is "
                                   "another process using it?"_s
                                << true;
        QTest::newRow("dpkg's own") << u"E: Could not get lock /var/lib/dpkg/lock. It is held by process 3121"_s << true;
        // apt translates what it says, but not the lock's name and the numbers.
        QTest::newRow("in German") << u"E: Sperre /var/lib/dpkg/lock-frontend konnte nicht erlangt werden. Sie wird "
                                      "von Prozess 3121 (apt) gehalten."_s
                                   << true;
        QTest::newRow("in Chinese") << u"E: \u65E0\u6CD5\u83B7\u5F97\u9501 /var/lib/dpkg/lock-frontend\u3002"
                                       "\u9501\u6B63\u7531\u8FDB\u7A0B 3121\uFF08apt\uFF09\u6301\u6709"_s
                                    << true;
        QTest::newRow("the lists'") << u"E: Could not get lock /var/lib/apt/lists/lock. It is held by process 3121 "
                                       "(apt-get)\nE: Unable to lock directory /var/lib/apt/lists/"_s
                                    << true;
        // When apt cannot tell who has it.
        QTest::newRow("nobody's name") << u"E: Could not get lock /var/lib/dpkg/lock-frontend - open (11: Resource "
                                          "temporarily unavailable)"_s
                                       << true;
        QTest::newRow("PackageKit's own") << u"Unable to lock package database! There is probably another application "
                                             "using it already."_s
                                          << true;
        QTest::newRow("read-only") << u"E: Could not open lock file /var/lib/dpkg/lock-frontend - open (30: Read-only "
                                      "file system)"_s
                                   << false;
        QTest::newRow("not root") << u"E: Could not open lock file /var/lib/dpkg/lock-frontend - open (13: Permission "
                                     "denied)\nE: Unable to acquire the dpkg frontend lock "
                                     "(/var/lib/dpkg/lock-frontend), are you root?"_s
                                  << false;
        QTest::newRow("interrupted") << u"E: dpkg was interrupted, you must manually run 'sudo dpkg --configure -a'"_s
                                     << false;
        QTest::newRow("sources") << u"E: The list of sources could not be read."_s << false;
        QTest::newRow("another file") << u"E: Could not read /etc/apt/x - read (11: Resource temporarily "
                                         "unavailable)"_s
                                      << false;
        QTest::newRow("nothing") << QString() << false;
    }

    void lock()
    {
        QFETCH(QString, details);
        QFETCH(bool, held);
        QCOMPARE(lockHeld(details), held);
    }

    void anyOtherProblemKeepsItsWords()
    {
        // The first line that says something, not a page of dpkg's log.
        QCOMPARE(problemText(16, u"Error while running the transaction: \nE: Sub-process returned an error code (1)\n"
                                  "more"_s),
                 u"Sub-process returned an error code (1)"_s);
        QCOMPARE(problemText(58, u"Error while installing package: installed foo package post-installation script "
                                 "subprocess returned error exit status 1"_s),
                 u"Error while installing package: installed foo package post-installation script subprocess returned "
                 "error exit status 1"_s);
        QCOMPARE(problemText(4, QString()), u"The package system stopped with error 4."_s);
        QVERIFY(problemText(16, QString(5000, u'x')).size() <= 300);
    }
};

QTEST_GUILESS_MAIN(TestUpdateLogic)
#include "tst_updatelogic.moc"
