// Numbers as people read them, and the plain names of services.
#include "plainnames.h"
#include "wording.h"

#include <QLocale>
#include <QTest>

using namespace Qt::StringLiterals;

class TestWording : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::Australia)); }

    void percent()
    {
        QCOMPARE(Wording::percent(0), u"0%"_s);
        // Tenths flicker, and tell nobody anything.
        QCOMPARE(Wording::percent(0.4), u"0%"_s);
        QCOMPARE(Wording::percent(0.6), u"1%"_s);
        QCOMPARE(Wording::percent(3.44), u"3%"_s);
        QCOMPARE(Wording::percent(9.97), u"10%"_s);
        QCOMPARE(Wording::percent(57.4), u"57%"_s);
        QCOMPARE(Wording::percent(100), u"100%"_s);
    }

    void memory()
    {
        const quint64 mb = 1024 * 1024;
        QCOMPARE(Wording::memory(0), u"0 MB"_s);
        QCOMPARE(Wording::memory(300 * 1024), u"0.3 MB"_s);
        QCOMPARE(Wording::memory(64 * mb), u"64 MB"_s);
        QCOMPARE(Wording::memory(1000 * mb), u"1.0 GB"_s);
        QCOMPARE(Wording::memory(1230 * mb), u"1.2 GB"_s);
        QCOMPARE(Wording::memoryOf(quint64(900) * mb, quint64(3888) * mb), u"0.9 of 3.8 GB"_s);
        QCOMPARE(Wording::memoryOf(100 * mb, 430 * mb), u"100 of 430 MB"_s);
    }

    void rate()
    {
        QCOMPARE(Wording::rate(0), u"0 KB/s"_s);
        QCOMPARE(Wording::rate(400), u"0.4 KB/s"_s);
        QCOMPARE(Wording::rate(420000), u"420 KB/s"_s);
        QCOMPARE(Wording::rate(1240000), u"1.2 MB/s"_s);
        QCOMPARE(Wording::rate(112000000), u"112 MB/s"_s);
    }

    void duration()
    {
        QCOMPARE(Wording::duration(0), u"Less than a minute"_s);
        QCOMPARE(Wording::duration(59), u"Less than a minute"_s);
        QCOMPARE(Wording::duration(60), u"1 minute"_s);
        QCOMPARE(Wording::duration(5 * 60 + 20), u"5 minutes"_s);
        QCOMPARE(Wording::duration(3600), u"1 hour"_s);
        QCOMPARE(Wording::duration(2 * 3600 + 5 * 60), u"2 hours 5 minutes"_s);
        QCOMPARE(Wording::duration(24 * 3600 + 3600), u"1 day 1 hour"_s);
        QCOMPARE(Wording::duration(3 * 24 * 3600 + 4 * 3600), u"3 days 4 hours"_s);
    }

    void namesServicesPlainly()
    {
        QCOMPARE(plainName(u"wpa_supplicant.service"_s, false).name, u"Wi-Fi"_s);
        QCOMPARE(plainName(u"wpa_supplicant.service"_s, false).glyph, u"wifi"_s);
        QCOMPARE(plainName(u"pipewire.service"_s, true).name, u"Sound"_s);
        QCOMPARE(plainName(u"getty@tty1.service"_s, false).name, u"Text Login"_s);
        // Another one, of the same name, of the computer's.
        QVERIFY(plainName(u"pipewire.service"_s, false).name.isEmpty());
        QVERIFY(plainName(u"nobody-knows.service"_s, false).name.isEmpty());
        QVERIFY(plainName(QString(), false).name.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestWording)
#include "tst_wording.moc"
