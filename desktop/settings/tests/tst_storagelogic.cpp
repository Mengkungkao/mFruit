// What the Storage page counts, and the Bin emptied, in folders of the
// test's own.
#include "storagelogic.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class TestStorageLogic : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString path(const QString &name) const { return m_dir.filePath(name); }

    void write(const QString &name, qsizetype size)
    {
        QDir().mkpath(QFileInfo(path(name)).path());
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(QByteArray(size, 'x')), size);
        QVERIFY(file.flush());
    }

    // What the system says a file or folder itself takes up.
    qulonglong taken(const QString &name) const
    {
        struct stat info = {};
        return lstat(QFile::encodeName(path(name)).constData(), &info) == 0 ? qulonglong(info.st_blocks) * 512 : 0;
    }

    StorageLogic::Counter counter(const std::function<bool()> &stop = {}) const
    {
        return StorageLogic::Counter(m_dir.path(), stop);
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_dir.isValid());
        for (const QString &name : QDir(m_dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot))
            QVERIFY(removeOne(name));
    }

    void countsEverythingInAFolder()
    {
        write(u"home/a"_s, 300'000);
        write(u"home/.hidden/deep/b"_s, 50'000);
        const qulonglong all = taken(u"home"_s) + taken(u"home/a"_s) + taken(u"home/.hidden"_s)
                               + taken(u"home/.hidden/deep"_s) + taken(u"home/.hidden/deep/b"_s);
        QVERIFY(all >= 350'000);
        QCOMPARE(counter().count(path(u"home"_s)), all);
        QCOMPARE(counter().count(path(u"home/a"_s)), taken(u"home/a"_s));
        QCOMPARE(counter().count(path(u"nowhere"_s)), 0ULL);
    }

    // A file of holes takes up what is in it, not what it says it is.
    void countsWhatIsTaken()
    {
        write(u"home/holes"_s, 10);
        QCOMPARE(::truncate(QFile::encodeName(path(u"home/holes"_s)).constData(), 1 << 30), 0);
        QVERIFY(counter().count(path(u"home/holes"_s)) < 1'000'000);
    }

    void leavesOutAFolder()
    {
        write(u"home/a"_s, 100'000);
        write(u"home/.local/share/Trash/files/b"_s, 500'000);
        const qulonglong bin = counter().count(path(u"home/.local/share/Trash"_s));
        QVERIFY(bin >= 500'000);
        QCOMPARE(counter().count(path(u"home"_s), {path(u"home/.local/share/Trash"_s)}),
                 counter().count(path(u"home"_s)) - bin);
    }

    // Links are not followed, and a file with two names is there once.
    void countsLinksOnce()
    {
        write(u"elsewhere/big"_s, 900'000);
        write(u"home/a"_s, 200'000);
        QVERIFY(QFile::link(path(u"elsewhere"_s), path(u"home/link"_s)));
        QVERIFY(QFile::link(path(u"elsewhere/big"_s), path(u"home/file"_s)));
        QVERIFY(counter().count(path(u"home"_s)) < 300'000);
        // A link that is asked for itself is not followed either.
        QVERIFY(counter().count(path(u"home/link"_s)) < 100'000);
        QCOMPARE(::link(QFile::encodeName(path(u"home/a"_s)).constData(),
                        QFile::encodeName(path(u"home/same"_s)).constData()), 0);
        QVERIFY(counter().count(path(u"home"_s)) < 300'000);
        // Nor is it counted again in another folder.
        QDir().mkpath(path(u"opt"_s));
        QCOMPARE(::link(QFile::encodeName(path(u"home/a"_s)).constData(),
                        QFile::encodeName(path(u"opt/same"_s)).constData()), 0);
        StorageLogic::Counter both = counter();
        QVERIFY(both.count(path(u"home"_s)) >= 200'000);
        QVERIFY(both.count(path(u"opt"_s)) < 100'000);
    }

    void goesOnPastWhatItCannotRead()
    {
        if (geteuid() == 0)
            QSKIP("root reads everything");
        write(u"home/closed/a"_s, 400'000);
        write(u"home/open/b"_s, 100'000);
        const QByteArray closed = QFile::encodeName(path(u"home/closed"_s));
        QCOMPARE(::chmod(closed.constData(), 0), 0);
        const qulonglong size = counter().count(path(u"home"_s));
        const qulonglong files = counter().countFiles(path(u"home"_s));
        QCOMPARE(::chmod(closed.constData(), 0700), 0);
        // The closed folder itself is there, once; it is no file, as apt's
        // own folder among the downloaded packages is not.
        QCOMPARE(size, taken(u"home"_s) + taken(u"home/closed"_s) + taken(u"home/open"_s) + taken(u"home/open/b"_s));
        QCOMPARE(files, taken(u"home/open/b"_s));
    }

    void stopsWhenAsked()
    {
        for (int i = 0; i < 20; ++i)
            write(u"home/%1"_s.arg(i), 100'000);
        int asked = 0;
        const qulonglong size = counter([&] { return ++asked > 5; }).count(path(u"home"_s));
        QVERIFY2(size < 1'000'000, qPrintable(QString::number(size)));
        QVERIFY(asked < 12);
    }

    // The size of a disk, and what can still be written. What the system
    // keeps for itself is in use.
    void space()
    {
        const StorageLogic::Space space = StorageLogic::space(m_dir.path());
        QVERIFY(space.total > 0);
        QVERIFY(space.available <= space.total);
        QCOMPARE(space.used(), space.total - space.available);
        QCOMPARE(StorageLogic::space(path(u"nowhere"_s)).total, 0ULL);
    }

    void sizeText_data()
    {
        QTest::addColumn<qulonglong>("bytes");
        QTest::addColumn<QString>("text");
        QTest::newRow("none") << 0ULL << u"0 KB"_s;
        QTest::newRow("a little") << 300ULL << u"1 KB"_s;
        QTest::newRow("a card") << 31'268'536'320ULL << u"31.3 GB"_s;
        QTest::newRow("megabytes") << 58'517'784ULL << u"59 MB"_s;
        QTest::newRow("a disk") << 2'000'398'934'016ULL << u"2.0 TB"_s;
        QTest::newRow("just under") << 999'400'000'000ULL << u"999.4 GB"_s;
    }

    void sizeText()
    {
        QLocale::setDefault(QLocale::c());
        QFETCH(qulonglong, bytes);
        QTEST(StorageLogic::sizeText(bytes), "text");
    }

    // The programs that the home screen shows.
    void appsShown()
    {
        const auto desktop = [&](const QString &name, const QByteArray &text) {
            QDir().mkpath(path(u"applications"_s));
            QFile file(path(u"applications/"_s + name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text);
        };
        desktop(u"vlc.desktop"_s, "[Desktop Entry]\nName=VLC\nExec=vlc\n");
        desktop(u"open.desktop"_s, "[Desktop Entry]\nName=Open\nNoDisplay=true\n");
        desktop(u"gone.desktop"_s, "[Desktop Entry]\nName=Gone\nHidden = true\n");
        // What an action or a comment says is not about the app.
        desktop(u"htop.desktop"_s, "[Desktop Entry]\nName=htop\n#NoDisplay=true\nNoDisplay=false\n"
                                   "[Desktop Action x]\nNoDisplay=true\n");
        desktop(u"mimeinfo.cache"_s, "x");
        QCOMPARE(StorageLogic::shownApps(path(u"applications"_s)),
                 (QStringList{path(u"applications/htop.desktop"_s), path(u"applications/vlc.desktop"_s)}));
        QCOMPARE(StorageLogic::shownApps(path(u"nowhere"_s)), QStringList());
    }

    // What dpkg-query -S says; a file can be in several packages.
    void packagesOfFiles()
    {
        QCOMPARE(StorageLogic::owners("vlc: /usr/share/applications/vlc.desktop\n"
                                      "libc6:arm64, libc6:armhf: /usr/share/applications/c.desktop\n"
                                      "diversion by dash from: /bin/sh\n"
                                      "vlc: /usr/share/applications/vlc-2.desktop\n"),
                 (QSet<QString>{u"vlc"_s, u"libc6"_s}));
        QCOMPARE(StorageLogic::owners(""), QSet<QString>());
    }

    // An app is every package made from its source: the package that has the
    // icon may hold little else.
    void sizeOfApps()
    {
        const QByteArray packages = "libreoffice\tlibreoffice-writer\t40000\tinstalled\n"
                                    "libreoffice\tlibreoffice-core\t150000\tinstalled\n"
                                    "libreoffice\tlibreoffice-gone\t9000\tconfig-files\n"
                                    "glibc\tlibc6\t12000\tinstalled\n"
                                    "rustdesk\trustdesk\t\tinstalled\n"
                                    "htop\thtop\t400\tinstalled\n";
        QCOMPARE(StorageLogic::packagesSize(packages, {u"libreoffice-writer"_s, u"htop"_s, u"rustdesk"_s}),
                 190'400ULL * 1024);
        QCOMPARE(StorageLogic::packagesSize(packages, {}), 0ULL);
        QCOMPARE(StorageLogic::packagesSize("", {u"htop"_s}), 0ULL);
    }

    void emptiesABin()
    {
        write(u"Trash/files/a"_s, 100'000);
        write(u"Trash/files/folder/deep/b"_s, 100'000);
        write(u"Trash/files/.hidden"_s, 10);
        write(u"Trash/info/a.trashinfo"_s, 60);
        write(u"Trash/directorysizes"_s, 60);
        QString problem;
        QVERIFY2(StorageLogic::emptyBin(path(u"Trash"_s), problem), qPrintable(problem));
        // The Bin itself stays, for the file manager.
        QCOMPARE(QDir(path(u"Trash"_s)).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name),
                 (QStringList{u"files"_s, u"info"_s}));
        for (const QString &name : {u"Trash/files"_s, u"Trash/info"_s})
            QVERIFY(QDir(path(name)).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
        // An empty one, or none, is as good.
        QVERIFY(StorageLogic::emptyBin(path(u"Trash"_s), problem));
        QVERIFY(StorageLogic::emptyBin(path(u"nowhere"_s), problem));
    }

    // Nothing outside the Bin is touched, whatever links there are in it.
    void neverLeavesTheBin()
    {
        write(u"precious/letter"_s, 1000);
        write(u"Trash/files/a"_s, 1000);
        QVERIFY(QFile::link(path(u"precious"_s), path(u"Trash/files/folder"_s)));
        QVERIFY(QFile::link(path(u"precious/letter"_s), path(u"Trash/files/letter"_s)));
        QVERIFY(QFile::link(u"../../precious"_s, path(u"Trash/files/up"_s)));
        QString problem;
        QVERIFY2(StorageLogic::emptyBin(path(u"Trash"_s), problem), qPrintable(problem));
        QVERIFY(QFile::exists(path(u"precious/letter"_s)));
        QVERIFY(QDir(path(u"Trash/files"_s)).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System
                                                    | QDir::NoDotAndDotDot));
        // A Bin whose own folder is a link to somewhere else is left alone.
        QVERIFY(QDir(path(u"Trash/files"_s)).removeRecursively());
        QVERIFY(QFile::link(path(u"precious"_s), path(u"Trash/files"_s)));
        QVERIFY(!StorageLogic::emptyBin(path(u"Trash"_s), problem));
        QVERIFY(!problem.isEmpty());
        QVERIFY(QFile::exists(path(u"precious/letter"_s)));
        // And so is one that is a link itself.
        QVERIFY(QFile::remove(path(u"Trash/files"_s)));
        QVERIFY(QFile::rename(path(u"Trash"_s), path(u"other"_s)));
        write(u"other/files/a"_s, 10);
        QVERIFY(QFile::link(path(u"other"_s), path(u"Trash"_s)));
        QVERIFY(!StorageLogic::emptyBin(path(u"Trash"_s), problem));
        QVERIFY(QFile::exists(path(u"other/files/a"_s)));
    }

    // A folder that says it is not to be changed was thrown away all the same.
    void emptiesWhatIsReadOnly()
    {
        write(u"Trash/files/folder/deep/a"_s, 1000);
        for (const QString &name : {u"Trash/files/folder/deep/a"_s, u"Trash/files/folder/deep"_s,
                                    u"Trash/files/folder"_s})
            QCOMPARE(::chmod(QFile::encodeName(path(name)).constData(), 0400), 0);
        QString problem;
        QVERIFY2(StorageLogic::emptyBin(path(u"Trash"_s), problem), qPrintable(problem));
        QVERIFY(!QFile::exists(path(u"Trash/files/folder"_s)));
    }

private:
    bool removeOne(const QString &name)
    {
        const QFileInfo info(path(name));
        return info.isDir() && !info.isSymLink() ? QDir(info.filePath()).removeRecursively()
                                                 : QFile::remove(info.filePath());
    }
};

QTEST_GUILESS_MAIN(TestStorageLogic)
#include "tst_storagelogic.moc"
