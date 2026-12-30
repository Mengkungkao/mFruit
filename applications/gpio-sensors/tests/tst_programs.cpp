// Saving the programs: never over one that is there.
#include "programs.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPrograms : public QObject
{
    Q_OBJECT

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(not there)");
    }

private Q_SLOTS:
    void savesInAFolderItMakes()
    {
        QTemporaryDir dir;
        const QString folder = dir.filePath(u"Documents/GPIO Programs"_s);
        QString error;
        const QString path = Programs::save(folder, u"led_gpio17.py"_s, u"# °C\n"_s, error);
        QCOMPARE(path, folder + u"/led_gpio17.py"_s);
        QCOMPARE(read(path), QByteArray("# °C\n"));
        QVERIFY(error.isEmpty());
    }

    void neverOverAnother()
    {
        QTemporaryDir dir;
        QString error;
        const auto save = [&](const QString &text) { return Programs::save(dir.path(), u"led.py"_s, text, error); };
        QCOMPARE(save(u"one\n"_s), dir.filePath(u"led.py"_s));
        QCOMPARE(save(u"two\n"_s), dir.filePath(u"led_2.py"_s));
        QCOMPARE(save(u"three\n"_s), dir.filePath(u"led_3.py"_s));
        // The same again is the one that is there.
        QCOMPARE(save(u"two\n"_s), dir.filePath(u"led_2.py"_s));
        QCOMPARE(read(dir.filePath(u"led.py"_s)), QByteArray("one\n"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 3);
    }

    void saysWhyItCannot()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(u"in the way"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QString error;
        QCOMPARE(Programs::save(file.fileName(), u"led.py"_s, u"one\n"_s, error), QString());
        QVERIFY(!error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPrograms)
#include "tst_programs.moc"
