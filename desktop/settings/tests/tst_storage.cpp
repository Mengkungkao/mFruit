// The space on the computer, what uses it and the Bin (Storage), in folders
// of the test's own; the USB drives (Drives) against a stand-in for UDisks;
// and opening the file manager and mFruit Store against one for
// mfruitos-core. The last two skip without what MockBus needs.
#include "drives.h"
#include "mockbus.h"
#include "mockplaces.h"
#include "mockudisks.h"
#include "storage.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestStorage : public QObject
{
    Q_OBJECT

private:
    MockPlaces *m_places = nullptr;
    MockBus m_bus;
    MockUDisks *m_disks = nullptr;

    // One of the parts: "600 MB", or "?" when it is not known yet.
    static QString size(const Storage &storage, const QString &id)
    {
        for (const QVariant &part : storage.parts()) {
            const QVariantMap map = part.toMap();
            if (map.value(u"id"_s) == id)
                return map.value(u"known"_s).toBool() ? map.value(u"text"_s).toString() : u"?"_s;
        }
        return u"none"_s;
    }

    static QStringList drives(const Drives &drives)
    {
        QStringList list;
        for (const QVariant &drive : drives.list()) {
            const QVariantMap map = drive.toMap();
            list.append(map.value(u"name"_s).toString() + u": "_s + map.value(u"text"_s).toString()
                        + (map.value(u"ejecting"_s).toBool() ? u" (ejecting)"_s : QString()));
        }
        return list;
    }

private Q_SLOTS:
    void initTestCase()
    {
        MockPlaces::isolate();
        MockBus::isolate();
        QLocale::setDefault(QLocale::c());
        m_places = new MockPlaces(this);
        if (!MockBus::available())
            return;
        QVERIFY2(m_bus.start(), qPrintable(m_bus.why()));
        m_disks = new MockUDisks(m_bus.bus(), this);
        QVERIFY(m_disks->start());
    }

    void init()
    {
        m_places->reset();
        if (m_disks)
            m_disks->reset();
    }

    // Known at once, without counting.
    void whatIsInUse()
    {
        const Storage storage;
        QCOMPARE(storage.summary(), u"6.9 GB of 31.3 GB"_s);
        QCOMPARE(storage.usedText(), u"6.9 GB of 31.3 GB used"_s);
        QCOMPARE(storage.availableText(), u"24.4 GB available"_s);
        QVERIFY(qAbs(storage.fullness() - 0.2197) < 0.001);
        QVERIFY(!storage.almostFull());
        QVERIFY(!storage.measuring());
        QCOMPARE(size(storage, u"apps"_s), u"?"_s);
        QCOMPARE(size(storage, u"system"_s), u"?"_s);
    }

    void almostFull_data()
    {
        QTest::addColumn<double>("total");
        QTest::addColumn<double>("available");
        QTest::addColumn<bool>("full");
        QTest::newRow("a small card") << 8e9 << 1e9 << false;
        QTest::newRow("a small card, full") << 8e9 << 0.7e9 << true;
        QTest::newRow("a disk") << 1e12 << 3e9 << false;
        QTest::newRow("a disk, full") << 1e12 << 1.9e9 << true;
        QTest::newRow("unknown") << 0. << 0. << false;
    }

    void almostFull()
    {
        QFETCH(double, total);
        QFETCH(double, available);
        m_places->setSpace(total, available);
        QTEST(Storage().almostFull(), "full");
    }

    void countsWhatUsesIt()
    {
        Storage storage;
        QSignalSpy active(&storage, &Storage::activeChanged);
        storage.setActive(true);
        QCOMPARE(active.count(), 1);
        QVERIFY(storage.measuring());
        QTRY_VERIFY(!storage.measuring());
        // An app is all of its source's packages.
        QCOMPARE(size(storage, u"apps"_s), u"600 MB"_s);
        QVERIFY(size(storage, u"files"_s).endsWith(u" KB"_s));
        QStringList ids;
        qulonglong all = 0;
        double share = 0;
        for (const QVariant &part : storage.parts()) {
            const QVariantMap map = part.toMap();
            ids.append(map.value(u"id"_s).toString());
            all += map.value(u"bytes"_s).toULongLong();
            share += map.value(u"share"_s).toDouble();
        }
        QCOMPARE(ids, (QStringList{u"apps"_s, u"files"_s, u"packages"_s, u"bin"_s, u"system"_s}));
        // Together they are what is in use.
        QCOMPARE(all, 31'268'536'320ULL - 24'400'000'000ULL);
        QVERIFY(qAbs(share - storage.fullness()) < 1e-9);
    }

    // What the person keeps is theirs, without the Bin and without programs.
    void theBinIsNotAmongTheFiles()
    {
        m_places->write(u"home/.local/share/Trash/files/film"_s, 30'000'000);
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        QCOMPARE(size(storage, u"bin"_s), u"30 MB"_s);
        QVERIFY2(size(storage, u"files"_s).endsWith(u" KB"_s), qPrintable(size(storage, u"files"_s)));
    }

    // More than is in use, as when files come while they are counted.
    void neverMoreThanIsInUse()
    {
        m_places->setSpace(1e9, 0.9e9);
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        QCOMPARE(size(storage, u"apps"_s), u"100 MB"_s);
        QCOMPARE(size(storage, u"files"_s), u"0 KB"_s);
        QCOMPARE(size(storage, u"system"_s), u"0 KB"_s);
    }

    void withoutDpkg()
    {
        m_places->remove(u"dpkg-query"_s);
        m_places->write(u"opt/tool/program"_s, 5'000'000);
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        QCOMPARE(size(storage, u"apps"_s), u"5 MB"_s);
    }

    // The page closed: it stops, and what was known stays for the next time.
    void stopsWhenThePageIsLeft()
    {
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        m_places->holdPackages(true);
        m_places->write(u"archives/more.deb"_s, 20'000'000);
        storage.setActive(false);
        storage.setActive(true);
        QTRY_COMPARE(size(storage, u"packages"_s), u"20 MB"_s);
        QVERIFY(storage.measuring());
        QCOMPARE(size(storage, u"apps"_s), u"600 MB"_s);
        QSignalSpy changed(&storage, &Storage::changed);
        storage.setActive(false);
        QVERIFY(!storage.measuring());
        QTest::qWait(300);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(size(storage, u"apps"_s), u"600 MB"_s);
        // And the thread does not hold up the end.
        storage.setActive(true);
        QTRY_VERIFY(storage.measuring());
    }

    void emptiesTheBin()
    {
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        QVERIFY(size(storage, u"bin"_s) != u"0 KB"_s);
        QSignalSpy failed(&storage, &Storage::failed);
        QSignalSpy measuring(&storage, &Storage::measuringChanged);
        storage.emptyBin();
        QVERIFY(storage.emptying());
        QTRY_VERIFY(!storage.emptying());
        QVERIFY(!m_places->exists(u"home/.local/share/Trash/files/old"_s));
        QVERIFY(!m_places->exists(u"home/.local/share/Trash/info/old.trashinfo"_s));
        QVERIFY(m_places->exists(u"home/letter"_s));
        // Counted again.
        QTRY_COMPARE(measuring.count(), 2);
        QVERIFY(!storage.measuring());
        QCOMPARE(failed.count(), 0);
        // The Bin's own folders, which stay, are not something in it.
        QCOMPARE(size(storage, u"bin"_s), u"0 KB"_s);
    }

    // Cleared, apt's folder is still there, with an empty one in it.
    void noPackages()
    {
        m_places->remove(u"archives/vlc.deb"_s);
        m_places->write(u"archives/lock"_s, 0);
        m_places->write(u"archives/partial/rest"_s, 0);
        Storage storage;
        storage.setActive(true);
        QTRY_VERIFY(!storage.measuring());
        QCOMPARE(size(storage, u"packages"_s), u"0 KB"_s);
    }

    void saysWhyTheBinIsNotEmpty()
    {
        m_places->spoilBin();
        m_places->write(u"opt/tool"_s, 100);
        Storage storage;
        QSignalSpy failed(&storage, &Storage::failed);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the Bin is not empty"_s));
        storage.emptyBin();
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), u"bin"_s);
        QVERIFY(!failed.first().at(1).toString().isEmpty());
        QVERIFY(m_places->exists(u"opt/tool"_s));
        QVERIFY(!storage.emptying());
    }

    void opensTheFilesAndTheStore()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        Storage storage;
        QSignalSpy failed(&storage, &Storage::failed);
        storage.openFiles();
        storage.openApps();
        QTRY_COMPARE(m_disks->calls().size(), 2);
        QCOMPARE(m_disks->calls(),
                 (QStringList{u"Launch pcmanfm.desktop file://"_s + m_places->path(u"home"_s),
                              u"Launch org.mfruitos.Store.desktop "_s}));
        QCOMPARE(failed.count(), 0);
        // No file manager, and a store that does not start.
        m_places->setFileManager(QString());
        storage.openFiles();
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), u"files"_s);
        m_disks->fail(u"LaunchUris"_s, u"org.mfruitos.Core1.Error.NoSuchApp"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not open org.mfruitos.Store"_s));
        storage.openApps();
        QTRY_COMPARE(failed.count(), 2);
        QCOMPARE(failed.at(1).first().toString(), u"apps"_s);
    }

    // Drives -----------------------------------------------------------------

    void listsUsbDrives()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        const QString stick = m_disks->addDrive(u"Ultra Fit"_s, {{u"Vendor"_s, u"SanDisk "_s}});
        m_disks->addVolume(stick, u"PHOTOS"_s, 32e9, u"/media/me/PHOTOS"_s);
        m_places->setSpace(31.9e9, 20e9, u"/media/me/PHOTOS"_s);
        const QString plain = m_disks->addDrive(u"Flash Disk"_s, {{u"Vendor"_s, u"Generic"_s}});
        m_disks->addVolume(plain, QString(), 8e9);
        // A card reader with no card in it.
        m_disks->addDrive(u"Reader"_s);
        // The disk the system runs from, by USB.
        const QString ssd = m_disks->addDrive(u"SSD"_s);
        m_disks->addVolume(ssd, u"bootfs"_s, 5e8, u"/boot/firmware"_s);
        m_disks->addVolume(ssd, u"data"_s, 5e11, u"/media/me/data"_s);
        Drives list;
        QVERIFY(list.list().isEmpty());
        list.setActive(true);
        QTRY_COMPARE(drives(list), (QStringList{u"Generic Flash Disk: 8.0 GB"_s, u"PHOTOS: 11.9 GB of 31.9 GB used"_s}));
        // One comes, and one goes.
        const QString third = m_disks->addDrive(u"Third"_s);
        m_disks->addVolume(third, u"MUSIC"_s, 64e9);
        QTRY_COMPARE(drives(list).size(), 3);
        m_disks->removeDrive(stick);
        QTRY_COMPARE(drives(list), (QStringList{u"Generic Flash Disk: 8.0 GB"_s, u"MUSIC: 64.0 GB"_s}));
        // Not while the page is closed.
        list.setActive(false);
        QSignalSpy changed(&list, &Drives::listChanged);
        m_disks->removeDrive(third);
        QTest::qWait(250);
        QCOMPARE(changed.count(), 0);
    }

    // Everything on it is closed, one after another, and then it is turned off.
    void ejectsADrive()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        const QString stick = m_disks->addDrive(u"Stick"_s);
        m_disks->addVolume(stick, u"ONE"_s, 1e9, u"/media/me/ONE"_s);
        m_disks->addVolume(stick, u"TWO"_s, 1e9);
        m_disks->addVolume(stick, u"THREE"_s, 1e9, u"/media/me/THREE"_s);
        Drives list;
        list.setActive(true);
        QTRY_COMPARE(drives(list).size(), 1);
        QSignalSpy ejected(&list, &Drives::ejected);
        QSignalSpy failed(&list, &Drives::failed);
        m_disks->hold(u"PowerOff"_s);
        list.eject(stick);
        QVERIFY(drives(list).first().endsWith(u"(ejecting)"_s));
        // Again, while it is on its way: once is enough.
        list.eject(stick);
        QTRY_COMPARE(m_disks->calls(), (QStringList{u"Unmount ONE"_s, u"Unmount THREE"_s, u"PowerOff Stick"_s}));
        QCOMPARE(ejected.count(), 0);
        m_disks->letGo();
        QTRY_COMPARE(ejected.count(), 1);
        QCOMPARE(ejected.first().first().toString(), u"ONE"_s);
        QTRY_VERIFY(drives(list).isEmpty());
        QCOMPARE(failed.count(), 0);
    }

    void ejectsOneThatCannotBeTurnedOff()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        const QString stick = m_disks->addDrive(u"Old"_s, {{u"CanPowerOff"_s, false}, {u"Ejectable"_s, false}});
        m_disks->addVolume(stick, u"OLD"_s, 1e9, u"/media/me/OLD"_s);
        Drives list;
        list.setActive(true);
        QTRY_COMPARE(drives(list).size(), 1);
        QSignalSpy ejected(&list, &Drives::ejected);
        list.eject(stick);
        QTRY_COMPARE(ejected.count(), 1);
        QCOMPARE(m_disks->calls(), QStringList{u"Unmount OLD"_s});
    }

    void saysWhyADriveStays_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("message");
        QTest::newRow("in use") << u"DeviceBusy"_s << u"An app is using it."_s;
        QTest::newRow("not allowed") << u"NotAuthorized"_s << u"Only an administrator can eject it."_s;
        QTest::newRow("something else") << u"Failed"_s << u"it says Failed"_s;
        // They put the password prompt away: they know.
        QTest::newRow("cancelled") << u"NotAuthorizedDismissed"_s << QString();
    }

    void saysWhyADriveStays()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        QFETCH(QString, error);
        QFETCH(QString, message);
        const QString stick = m_disks->addDrive(u"Stick"_s);
        m_disks->addVolume(stick, u"ONE"_s, 1e9, u"/media/me/ONE"_s);
        Drives list;
        list.setActive(true);
        QTRY_COMPARE(drives(list).size(), 1);
        QSignalSpy ejected(&list, &Drives::ejected);
        QSignalSpy failed(&list, &Drives::failed);
        m_disks->fail(u"Unmount"_s, error);
        if (!message.isEmpty())
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not eject"_s));
        list.eject(stick);
        QTRY_VERIFY(!drives(list).first().endsWith(u"(ejecting)"_s));
        QCOMPARE(failed.count(), message.isEmpty() ? 0 : 1);
        if (!message.isEmpty()) {
            QCOMPARE(failed.first().first().toString(), u"ONE"_s);
            QVERIFY2(failed.first().at(1).toString().startsWith(message), qPrintable(failed.first().at(1).toString()));
        }
        QCOMPARE(ejected.count(), 0);
        // It is not turned off, and can be tried again.
        QCOMPARE(m_disks->calls(), QStringList{u"Unmount ONE"_s});
        if (!message.isEmpty())
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not eject"_s));
        list.eject(stick);
        QTRY_COMPARE(m_disks->calls().size(), 2);
        QTRY_COMPARE(failed.count(), message.isEmpty() ? 0 : 2);
    }

    // Pulled out while the page shows it, or on its way out.
    void aDrivePulledOut()
    {
        if (!m_disks)
            QSKIP("needs dbus-daemon and python3-dbusmock");
        const QString stick = m_disks->addDrive(u"Stick"_s);
        m_disks->addVolume(stick, u"ONE"_s, 1e9, u"/media/me/ONE"_s);
        Drives list;
        list.setActive(true);
        QTRY_COMPARE(drives(list).size(), 1);
        m_disks->hold(u"Unmount"_s);
        list.eject(stick);
        QTRY_COMPARE(m_disks->calls().size(), 1);
        m_disks->removeDrive(stick);
        QTest::qWait(250);
        QCOMPARE(drives(list).size(), 1);
        m_disks->fail(u"Unmount"_s, u"NotMounted"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"not turned off"_s));
        m_disks->letGo();
        QTRY_VERIFY(drives(list).isEmpty());
        // What is not there is not ejected.
        list.eject(stick);
        QVERIFY(drives(list).isEmpty());
    }

    void withoutUDisks()
    {
        const QByteArray address = qgetenv("DBUS_SYSTEM_BUS_ADDRESS");
        Drives list;
        QVERIFY(list.list().isEmpty());
        list.eject(u"/org/freedesktop/UDisks2/drives/none"_s);
        QVERIFY(list.list().isEmpty());
        QCOMPARE(qgetenv("DBUS_SYSTEM_BUS_ADDRESS"), address);
    }
};

QTEST_GUILESS_MAIN(TestStorage)
#include "tst_storage.moc"
