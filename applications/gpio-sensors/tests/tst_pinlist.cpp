// The pins of the header: what each is, and whether it can be used.
#include "pinlist.h"

#include <QAbstractItemModelTester>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPinList : public QObject
{
    Q_OBJECT

    static QJsonObject look(const char *json) { return QJsonDocument::fromJson(json).object(); }

    static void fill(PinList &pins)
    {
        pins.setHeader({{.number = 1, .name = u"3V3"_s},
                        {.number = 3, .name = u"GPIO2"_s, .gpio = 2, .functions = {u"SDA"_s}},
                        {.number = 6, .name = u"GND"_s},
                        {.number = 11, .name = u"GPIO17"_s, .gpio = 17},
                        {.number = 27, .name = u"GPIO0"_s, .gpio = 0, .functions = {u"ID_SD"_s}}});
    }

private Q_SLOTS:
    void whatEachIs()
    {
        PinList pins;
        const QAbstractItemModelTester tester(&pins);
        fill(pins);
        QCOMPARE(pins.rowCount(), 5);
        QCOMPARE(pins.gpios(), (QList<int>{2, 17, 0}));
        QCOMPARE(pins.pin(1).value(u"state"_s), u"power"_s);
        QCOMPARE(pins.pin(6).value(u"state"_s), u"ground"_s);
        // Nobody has looked yet.
        QCOMPARE(pins.pin(11).value(u"state"_s), u"unknown"_s);
        QCOMPARE(pins.pin(11).value(u"level"_s), -1);
        QCOMPARE(pins.pin(11).value(u"gpio"_s), 17);
        QCOMPARE(pins.pin(3).value(u"functions"_s), u"SDA"_s);
        QVERIFY(pins.pin(99).isEmpty());
        QCOMPARE(pins.withFunction(u"SDA"_s), 3);
        QCOMPARE(pins.withFunction(u"MOSI"_s), 0);
    }

    void aFreePinAndItsLevel()
    {
        PinList pins;
        fill(pins);
        QSignalSpy changed(&pins, &PinList::pinChanged);
        QSignalSpy data(&pins, &QAbstractItemModel::dataChanged);
        pins.look(look(R"({"17":{"level":1,"mode":"input","function":"","user":""}})"));
        QCOMPARE(pins.pin(11).value(u"state"_s), u"free"_s);
        QCOMPARE(pins.pin(11).value(u"level"_s), 1);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first(), 11);
        QCOMPARE(data.size(), 1);
        QCOMPARE(pins.data(pins.index(3), PinList::LevelRole), 1);
        QCOMPARE(pins.data(pins.index(3), PinList::StateRole), u"free"_s);
        // One the header does not have, and nothing new.
        pins.look(look(R"({"99":{"level":1,"mode":"input","function":"","user":""}})"));
        pins.look(look(R"({"17":{"level":1,"mode":"input","function":"","user":""}})"));
        QCOMPARE(changed.size(), 1);
    }

    void whatIsLocked_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("lock");
        QTest::newRow("I2C") << QByteArray(R"({"mode":"other","function":"SDA1","user":"kernel"})") << u"i2c"_s;
        QTest::newRow("SPI") << QByteArray(R"({"mode":"other","function":"SPI0_MOSI","user":"kernel"})") << u"spi"_s;
        QTest::newRow("SPI's chip select") << QByteArray(R"({"mode":"output","function":"","user":"spi0 CS1"})")
                                          << u"spi"_s;
        QTest::newRow("serial port") << QByteArray(R"({"mode":"other","function":"TXD1","user":""})") << u"serial"_s;
        QTest::newRow("something else on it") << QByteArray(R"({"mode":"other","function":"PWM0_1","user":""})")
                                              << u"function"_s;
        QTest::newRow("a program") << QByteArray(R"({"mode":"output","function":"","user":"lg"})") << u"program"_s;
        QTest::newRow("a driver") << QByteArray(R"({"mode":"input","function":"","user":"kernel"})") << u"program"_s;
        QTest::newRow("nothing") << QByteArray(R"({"mode":"output","function":"","user":""})") << QString();
    }
    void whatIsLocked()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, lock);
        PinList pins;
        fill(pins);
        pins.look({{u"17"_s, look(json)}});
        QCOMPARE(pins.pin(11).value(u"lock"_s), lock);
        QCOMPARE(pins.pin(11).value(u"state"_s), lock.isEmpty() ? u"free"_s : u"locked"_s);
    }

    // The two a HAT says what it is on: never free.
    void theHatsPinsAreLocked()
    {
        PinList pins;
        fill(pins);
        pins.look(look(R"({"0":{"level":1,"mode":"input","function":"","user":""}})"));
        QCOMPARE(pins.pin(27).value(u"state"_s), u"locked"_s);
        QCOMPARE(pins.pin(27).value(u"lock"_s), u"hat"_s);
    }

    void onesThatAreOurs()
    {
        PinList pins;
        fill(pins);
        pins.look(look(R"({"17":{"level":0,"mode":"input","function":"","user":""}})"));
        pins.setMine(17, {{u"as"_s, u"pwm"_s}, {u"value"_s, 0.4}});
        QCOMPARE(pins.pin(11).value(u"state"_s), u"mine"_s);
        QCOMPARE(pins.pin(11).value(u"as"_s), u"pwm"_s);
        QCOMPARE(pins.pin(11).value(u"value"_s), 0.4);
        QCOMPARE(pins.data(pins.index(3), PinList::AsRole), u"pwm"_s);
        QCOMPARE(pins.data(pins.index(3), PinList::ValueRole), 0.4);
        QCOMPARE(pins.mine(), QList<int>{17});
        pins.setProgram(17, u"dim_gpio17.py"_s, u"# dims\n"_s);
        QCOMPARE(pins.pin(11).value(u"file"_s), u"dim_gpio17.py"_s);
        pins.setMine(17, {});
        QCOMPARE(pins.pin(11).value(u"state"_s), u"free"_s);
        QCOMPARE(pins.pin(11).value(u"as"_s), QString());
        QVERIFY(pins.mine().isEmpty());
        // Its program is still there to take along.
        QCOMPARE(pins.pin(11).value(u"program"_s), u"# dims\n"_s);
    }
};

QTEST_GUILESS_MAIN(TestPinList)
#include "tst_pinlist.moc"
