// What the window works with: the header from mfruitos-hardware, the pins and
// sensors through the helper, and programs opened in Thonny. The helper and
// both services are stand-ins (standins.h). Skipped without dbus-daemon.
#include "bench.h"
#include "standins.h"
#include "testbus.h"

#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

class TestBench : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        if (!m_bus.start())
            QSKIP(qPrintable(m_bus.why()));
        QVERIFY(m_board.start());
        QVERIFY(m_core.start());
        QVERIFY(m_shell.start());
    }

    void init()
    {
        m_board.reset();
        m_core.reset();
        m_shell.shown.clear();
        m_folder = std::make_unique<QTemporaryDir>();
        make();
    }

    void cleanup()
    {
        m_bench.reset();
    }

    void getsReady()
    {
        QCOMPARE(m_bench->state(), Bench::Starting);
        ready();
        QCOMPARE(m_bench->pins()->rowCount(), 12);
        QCOMPARE(m_bench->i2c()->bus(), 1);
        QCOMPARE(m_bench->i2c()->wires(), u"SDA to pin 3, SCL to pin 5"_s);
        QCOMPARE(m_helper->starts(), 1);
    }

    void aBoardItDoesNotKnow()
    {
        m_board.setKnown(false);
        make();
        QTRY_COMPARE(m_bench->state(), Bench::NoBoard);
        QCOMPARE(m_helper->starts(), 0);
    }

    void aHelperThatCannotWork()
    {
        make(false);
        QTRY_COMPARE(m_helper->starts(), 1);
        m_helper->say(R"({"event":"failed","detail":"ImportError: no gpiozero"})");
        QCOMPARE(m_bench->state(), Bench::Failed);
        QCOMPARE(m_bench->problem(), u"ImportError: no gpiozero"_s);
        // It ends then, and is not started again.
        m_helper->crash();
        QTest::qWait(50);
        QCOMPARE(m_helper->starts(), 1);
    }

    void looksWhileItIsWatched()
    {
        ready();
        QVERIFY(m_helper->told().isEmpty());
        m_bench->setWatching(true);
        QCOMPARE(m_helper->told(), QStringList{u"watch [2,3,4,14,0,17,18]"_s});
        m_helper->say(R"({"event":"pins","pins":{"17":{"level":1,"mode":"input","function":"","user":""}}})");
        QCOMPARE(m_bench->pins()->pin(11).value(u"level"_s), 1);
        m_bench->setWatching(false);
        QCOMPARE(m_helper->told(), QStringList{u"watch []"_s});
    }

    // Asked to before it is ready, it does so then.
    void watchedFromTheStart()
    {
        m_bench->setWatching(true);
        ready();
        QCOMPARE(m_helper->told(), QStringList{u"watch [2,3,4,14,0,17,18]"_s});
    }

    void drivesAPin()
    {
        ready();
        QSignalSpy changed(m_bench.get(), &Bench::pinChanged);
        m_bench->setSelected(11);
        QCOMPARE(m_bench->pin().value(u"name"_s), u"GPIO17"_s);
        m_bench->output(17, true);
        QCOMPARE(m_helper->told(), QStringList{u"output 17 true"_s});
        QTRY_COMPARE(m_bench->pin().value(u"as"_s), u"output"_s);
        QCOMPARE(m_bench->pin().value(u"on"_s), true);
        QCOMPARE(m_bench->pin().value(u"file"_s), u"output_gpio17.py"_s);
        QCOMPARE(m_bench->pin().value(u"program"_s), u"# output on GPIO17\n"_s);
        QVERIFY(changed.size() >= 2);
        m_bench->blink(17, 0.5, 0.25);
        QCOMPARE(m_helper->told(), QStringList{u"blink 17 0.25 0.5"_s});
        QTRY_COMPARE(m_bench->pin().value(u"on_time"_s), 0.5);
        m_bench->input(17, u"up"_s);
        QCOMPARE(m_helper->told(), QStringList{u"input 17 \"up\""_s});
        QTRY_COMPARE(m_bench->pin().value(u"pull"_s), u"up"_s);
        // What it was before is gone.
        QVERIFY(!m_bench->pin().contains(u"on_time"_s));
        m_bench->release(17);
        QCOMPARE(m_helper->told(), QStringList{u"release 17"_s});
        QTRY_COMPARE(m_bench->pin().value(u"as"_s), QString());
    }

    // A slider says more than the helper has to hear: one at a time, and the
    // last one always.
    void aSliderIsHeardOneAtATime()
    {
        make(false);
        ready();
        for (const double value : {0.1, 0.2, 0.3})
            m_bench->pwm(18, value);
        QCOMPARE(m_helper->told(), QStringList{u"pwm 18 0.1"_s});
        const auto done = u"{\"event\":\"pin\",\"gpio\":18,\"as\":\"pwm\",\"value\":%1,\"file\":\"\",\"program\":\"\"}"_s;
        m_helper->say(done.arg(0.1));
        QCOMPARE(m_helper->told(), QStringList{u"pwm 18 0.3"_s});
        m_helper->say(done.arg(0.3));
        QVERIFY(m_helper->told().isEmpty());
        // Something else meanwhile: the slider's rest is not wanted any more.
        m_bench->pwm(18, 0.4);
        m_bench->pwm(18, 0.5);
        m_bench->release(18);
        QCOMPARE(m_helper->told(), (QStringList{u"pwm 18 0.4"_s, u"release 18"_s}));
        m_helper->say(done.arg(0.4));
        m_helper->say(R"({"event":"released","gpio":18})");
        QVERIFY(m_helper->told().isEmpty());
        QCOMPARE(m_bench->pins()->pin(12).value(u"as"_s), QString());
        // And refused, it can be tried again.
        m_bench->pwm(18, 0.6);
        m_helper->say(R"({"event":"refused","gpio":18,"why":"busy"})");
        m_bench->pwm(18, 0.7);
        QCOMPARE(m_helper->told(), (QStringList{u"pwm 18 0.6"_s, u"pwm 18 0.7"_s}));
    }

    void aPinItCannotHave()
    {
        make(false);
        ready();
        QSignalSpy refused(m_bench.get(), &Bench::refused);
        m_bench->output(17, true);
        m_helper->say(R"({"event":"refused","gpio":17,"why":"busy"})");
        QCOMPARE(m_bench->notice(), u"Another program uses GPIO17."_s);
        QCOMPARE(refused.size(), 1);
        QCOMPARE(m_bench->pins()->pin(11).value(u"as"_s), QString());
        m_helper->say(R"({"event":"refused","gpio":17,"why":"error","detail":"no such pin"})");
        QCOMPARE(m_bench->notice(), u"GPIO17 could not be used: no such pin"_s);
        // The next thing that works takes it away, and so does another pin.
        m_helper->say(R"({"event":"pin","gpio":17,"as":"output","on":true,"file":"","program":""})");
        QCOMPARE(m_bench->notice(), QString());
        m_helper->say(R"({"event":"refused","gpio":17,"why":"busy"})");
        m_bench->setSelected(12);
        QCOMPARE(m_bench->notice(), QString());
    }

    // The kernel leaves a pin on when its program crashes: started again, the
    // helper switches off what was on.
    void aHelperThatCrashes()
    {
        ready();
        m_bench->setWatching(true);
        m_bench->output(17, true);
        QTRY_COMPARE(m_bench->pins()->mine(), QList<int>{17});
        m_helper->told();
        m_helper->crash();
        QVERIFY(m_bench->pins()->mine().isEmpty());
        QTRY_COMPARE(m_helper->starts(), 2);
        QTRY_COMPARE(m_bench->state(), Bench::Ready);
        QCOMPARE(m_helper->told(), (QStringList{u"input 17 \"none\""_s, u"release 17"_s,
                                                u"watch [2,3,4,14,0,17,18]"_s}));
        QTest::qWait(50);
        QVERIFY(m_bench->pins()->mine().isEmpty());
        QCOMPARE(m_bench->notice(), u"Something went wrong, and the pins were switched off."_s);
    }

    void aHelperThatCrashesAgainAndAgain()
    {
        make(false);
        QTRY_COMPARE(m_helper->starts(), 1);
        for (int i = 0; i < 10; ++i)
            m_helper->crash();
        QTRY_COMPARE(m_bench->state(), Bench::Failed);
        QVERIFY(m_helper->starts() <= 4);
        QCOMPARE(m_bench->problem(), u"it crashed"_s);
    }

    void scansTheBus()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        QVERIFY(!i2c->scanned());
        i2c->scan();
        QVERIFY(i2c->scanning());
        i2c->scan();
        QCOMPARE(m_helper->told(), QStringList{u"scan 1"_s});
        m_helper->say(R"({"event":"found","bus":1,"devices":[{"address":118,"sensors":["BME280","BMP280"],"used":false},{"address":104,"sensors":[],"used":true}],"file":"scan_i2c.py","program":"scans()\n"})");
        QVERIFY(!i2c->scanning());
        QVERIFY(i2c->scanned());
        QCOMPARE(i2c->devices().size(), 2);
        const QVariantMap first = i2c->devices().at(0).toMap();
        QCOMPARE(first.value(u"address"_s), 118);
        QCOMPARE(first.value(u"name"_s), u"0x76"_s);
        QCOMPARE(first.value(u"sensors"_s), u"BME280 or BMP280"_s);
        QCOMPARE(i2c->devices().at(1).toMap().value(u"used"_s), true);
        QCOMPARE(i2c->program(), u"scans()\n"_s);
        QCOMPARE(i2c->file(), u"scan_i2c.py"_s);
        i2c->scan();
        m_helper->say(R"({"event":"scan-failed","bus":1,"why":"stuck"})");
        QVERIFY(!i2c->scanning());
        QCOMPARE(i2c->scanProblem(), u"stuck"_s);
        QVERIFY(i2c->devices().isEmpty());
    }

    void readsASensor()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->read(118);
        QCOMPARE(i2c->address(), 118);
        QCOMPARE(m_helper->told(), QStringList{u"sensor 118 1"_s});
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","file":"read_bme280.py","program":"reads()\n"})");
        m_helper->say(R"({"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.5","unit":"°C"}]})");
        QCOMPARE(i2c->sensor(), u"BME280"_s);
        QCOMPARE(i2c->program(), u"reads()\n"_s);
        QCOMPARE(i2c->values().at(0).toMap().value(u"value"_s), u"21.5"_s);
        // Pulled out, its numbers are not those of now.
        m_helper->say(R"({"event":"sensor-failed","address":118,"why":"gone"})");
        QCOMPARE(i2c->sensorProblem(), u"gone"_s);
        QVERIFY(i2c->values().isEmpty());
        m_helper->say(R"({"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.6","unit":"°C"}]})");
        QCOMPARE(i2c->sensorProblem(), QString());
        // One that is said late, of the sensor before.
        i2c->read(68);
        QVERIFY(i2c->values().isEmpty());
        m_helper->say(R"({"event":"reading","address":118,"sensor":"BME280","values":[]})");
        QCOMPARE(i2c->sensor(), QString());
        i2c->stop();
        QCOMPARE(m_helper->told(), (QStringList{u"sensor 68 1"_s, u"sensor"_s}));
        QCOMPARE(i2c->address(), -1);
    }

    // Read again after a crash.
    void aCrashWhileASensorIsRead()
    {
        ready();
        m_bench->i2c()->read(118);
        m_helper->told();
        m_helper->crash();
        QTRY_COMPARE(m_helper->starts(), 2);
        QTRY_COMPARE(m_bench->state(), Bench::Ready);
        QCOMPARE(m_helper->told(), QStringList{u"sensor 118 1"_s});
        // No pin was on.
        QCOMPARE(m_bench->notice(), QString());
    }

    // It is turned on in Settings while the window is open.
    void i2cThatIsTurnedOn()
    {
        m_board.setI2c({});
        make();
        ready();
        QCOMPARE(m_bench->i2c()->bus(), -1);
        m_bench->i2c()->scan();
        QVERIFY(m_helper->told().isEmpty());
        m_board.setI2c(u"/dev/i2c-7"_s);
        m_bench->refresh();
        QTRY_COMPARE(m_bench->i2c()->bus(), 7);
        m_bench->i2c()->scan();
        QCOMPARE(m_helper->told(), QStringList{u"scan 7"_s});
    }

    // Thonny could not have the pin while this app has it.
    void opensAPinsProgramOnceThePinIsFree()
    {
        make(false);
        ready();
        m_helper->say(R"({"event":"pin","gpio":17,"as":"output","on":true,"file":"led_gpio17.py","program":"led()\n"})");
        m_bench->openPinProgram(17);
        QCOMPARE(m_helper->told(), QStringList{u"release 17"_s});
        QTest::qWait(50);
        QVERIFY(m_core.launched().isEmpty());
        m_helper->say(R"({"event":"released","gpio":17})");
        const QString path = m_folder->filePath(u"led_gpio17.py"_s);
        QTRY_COMPARE(m_core.launched(), QStringList{u"org.thonny.Thonny.desktop "_s + QUrl::fromLocalFile(path).toString()});
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("led()\n"));
        // It is free already: at once.
        m_core.reset();
        m_shell.shown.clear();
        m_bench->openPinProgram(17);
        QTRY_COMPARE(m_core.launched().size(), 1);
        QVERIFY(m_helper->told().isEmpty());
    }

    void stopsAndGoesOn()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->pause();
        i2c->restart();
        i2c->calibrate();
        QVERIFY(m_helper->told().isEmpty());
        QVERIFY(!i2c->reading());
        i2c->read(118);
        QVERIFY(i2c->reading());
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","calibrates":false,"file":"read_bme280.py","program":"reads()\n"})");
        m_helper->say(R"({"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.5","unit":"°C"}]})");
        QCOMPARE(i2c->history()->size(), 1);
        m_helper->told();
        // What it said last stays, with its line; one that comes late does not count.
        i2c->pause();
        QCOMPARE(m_helper->told(), QStringList{u"sensor"_s});
        QVERIFY(!i2c->reading());
        QCOMPARE(i2c->sensorProblem(), u"stopped"_s);
        m_helper->say(R"({"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"30.0","unit":"°C"}]})");
        QCOMPARE(i2c->values().at(0).toMap().value(u"value"_s), u"21.5"_s);
        QCOMPARE(i2c->history()->size(), 1);
        i2c->pause();
        QVERIFY(m_helper->told().isEmpty());
        // The helper that is started again leaves it alone.
        i2c->resume();
        QVERIFY(m_helper->told().isEmpty());
        i2c->goOn();
        QCOMPARE(m_helper->told(), QStringList{u"sensor 118 1"_s});
        QVERIFY(i2c->reading());
        QCOMPARE(i2c->history()->size(), 1);
        QCOMPARE(i2c->sensor(), u"BME280"_s);
        i2c->goOn();
        QVERIFY(m_helper->told().isEmpty());
        // From the start: its line is empty, and its name is still there.
        i2c->restart();
        QCOMPARE(m_helper->told(), QStringList{u"sensor 118 1"_s});
        QCOMPARE(i2c->history()->size(), 0);
        QCOMPARE(i2c->sensor(), u"BME280"_s);
        i2c->pause();
        i2c->restart();
        QVERIFY(i2c->reading());
    }

    void calibrates()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->read(118);
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","calibrates":false,"file":"a.py","program":"a\n"})");
        m_helper->told();
        QVERIFY(!i2c->calibrates());
        i2c->calibrate();
        QVERIFY(m_helper->told().isEmpty());
        i2c->read(104);
        const QString sensor = uR"({"event":"sensor","address":104,"sensor":"MPU6050","calibrates":true,"file":"read_mpu6050.py","program":"%1"})"_s;
        m_helper->say(sensor.arg(u"one"_s));
        m_helper->told();
        QVERIFY(i2c->calibrates());
        i2c->calibrate();
        i2c->calibrate();
        QCOMPARE(m_helper->told(), QStringList{u"calibrate"_s});
        QVERIFY(i2c->calibrating());
        m_helper->say(sensor.arg(u"two"_s));
        m_helper->say(R"({"event":"calibrated","address":104})");
        QVERIFY(!i2c->calibrating());
        QCOMPARE(i2c->calibration(), u"done"_s);
        QCOMPARE(i2c->program(), u"two"_s);
        i2c->calibrate();
        QCOMPARE(i2c->calibration(), QString());
        m_helper->say(R"({"event":"calibration-failed","address":104,"why":"moved"})");
        QVERIFY(!i2c->calibrating());
        QCOMPARE(i2c->calibration(), u"moved"_s);
        // Its answer will not come any more.
        i2c->calibrate();
        i2c->pause();
        QVERIFY(!i2c->calibrating());
        i2c->goOn();
        i2c->calibrate();
        i2c->resume();
        QVERIFY(!i2c->calibrating());
        i2c->read(118);
        QVERIFY(!i2c->calibrates());
        QCOMPARE(i2c->calibration(), QString());
    }

    void turns()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->read(104);
        QVERIFY(!i2c->turns());
        QSignalSpy changed(i2c, &I2c::changed);
        m_helper->say(R"({"event":"motion","address":104,"q":[0.5,0.5,-0.5,0.5]})");
        QVERIFY(i2c->turns());
        QCOMPARE(i2c->attitude(), QQuaternion(0.5, 0.5, -0.5, 0.5));
        // Thirty times a second, only what turns hears of it.
        QCOMPARE(changed.size(), 0);
        m_helper->say(R"({"event":"motion","address":118,"q":[1,0,0,0]})");
        QCOMPARE(i2c->attitude(), QQuaternion(0.5, 0.5, -0.5, 0.5));
        i2c->read(118);
        QVERIFY(!i2c->turns());
    }

    // X, Y and Z of one thing share a graph; the graphs stay while the numbers
    // change.
    void graphs()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->read(104);
        QSignalSpy changed(i2c, &I2c::graphsChanged);
        const QString reading = uR"({"event":"reading","address":104,"sensor":"MPU6050","values":[{"name":"Accel X","value":"%1","unit":"g"},{"name":"Accel Y","value":"0.00","unit":"g"},{"name":"Accel Z","value":"1.00","unit":"g"},{"name":"Temperature","value":"25.0","unit":"°C"}]})"_s;
        m_helper->say(reading.arg(u"0.10"_s));
        m_helper->say(reading.arg(u"-0.10"_s));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(i2c->graphs().size(), 2);
        const QVariantMap accel = i2c->graphs().at(0).toMap();
        QCOMPARE(accel.value(u"name"_s), u"Accel"_s);
        QCOMPARE(accel.value(u"unit"_s), u"g"_s);
        QCOMPARE(accel.value(u"values"_s), (QVariantList{0, 1, 2}));
        QCOMPARE(accel.value(u"least"_s).toDouble(), 0.2);
        const QVariantMap temperature = i2c->graphs().at(1).toMap();
        QCOMPARE(temperature.value(u"name"_s), u"Temperature"_s);
        QCOMPARE(temperature.value(u"values"_s), QVariantList{3});
        QCOMPARE(temperature.value(u"least"_s).toDouble(), 2.0);
        QCOMPARE(i2c->history()->size(), 2);
        // A loose wire does not take them away.
        m_helper->say(R"({"event":"sensor-failed","address":104,"why":"gone"})");
        QCOMPARE(i2c->graphs().size(), 2);
        i2c->read(118);
        QVERIFY(i2c->graphs().isEmpty());
        QCOMPARE(i2c->history()->size(), 0);
    }

    void controlsAPin()
    {
        ready();
        I2c *i2c = m_bench->i2c();
        i2c->control(0, true, 30, 17);
        QVERIFY(m_helper->told().isEmpty());
        i2c->read(118);
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","file":"read_bme280.py","program":"reads()\n"})");
        m_helper->told();
        i2c->control(0, true, 30.5, 17);
        QCOMPARE(m_helper->told(), QStringList{u"rule true 17 30.5 0"_s});
        QVERIFY(i2c->rule().isEmpty());
        const QString rule = uR"({"event":"rule","value":0,"above":true,"limit":30.5,"back":30.0,"gpio":17,"on":%1,"file":"bme280_gpio17.py","program":"rules()\n"})"_s;
        m_helper->say(rule.arg(u"false"_s));
        QCOMPARE(i2c->rule().value(u"gpio"_s), 17);
        QCOMPARE(i2c->rule().value(u"on"_s), false);
        QCOMPARE(i2c->program(), u"rules()\n"_s);
        QCOMPARE(i2c->file(), u"bme280_gpio17.py"_s);
        m_helper->say(rule.arg(u"true"_s));
        QCOMPARE(i2c->rule().value(u"on"_s), true);
        // It would switch the pin while the sensor says what it should not.
        i2c->pause();
        QVERIFY(!i2c->rule().isEmpty());
        i2c->goOn();
        m_helper->told();
        i2c->endControl();
        QCOMPARE(m_helper->told(), QStringList{u"rule"_s});
        m_helper->say(R"({"event":"rule-ended","why":"asked"})");
        QVERIFY(i2c->rule().isEmpty());
        QCOMPARE(i2c->ruleProblem(), QString());
        QCOMPARE(i2c->program(), u"reads()\n"_s);
        i2c->endControl();
        QVERIFY(m_helper->told().isEmpty());
        // Refused, and tried again.
        i2c->control(0, true, 30, 17);
        m_helper->say(R"({"event":"rule-ended","why":"busy"})");
        QCOMPARE(i2c->ruleProblem(), u"busy"_s);
        i2c->control(0, true, 30, 17);
        QCOMPARE(i2c->ruleProblem(), QString());
        m_helper->say(rule.arg(u"true"_s));
        // The helper that is started again knows nothing of it.
        i2c->resume();
        QVERIFY(i2c->rule().isEmpty());
        QCOMPARE(i2c->ruleProblem(), u"error"_s);
        i2c->read(68);
        QCOMPARE(i2c->ruleProblem(), QString());
        // Left, the sensor takes its pin with it.
        m_helper->say(rule.arg(u"true"_s));
        m_helper->told();
        i2c->stop();
        QCOMPARE(m_helper->told(), (QStringList{u"rule"_s, u"sensor"_s}));
    }

    // Its program needs the pin and the sensor.
    void opensARulesProgram()
    {
        ready();
        m_bench->i2c()->read(118);
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","file":"read_bme280.py","program":"reads()\n"})");
        m_helper->say(R"({"event":"rule","value":0,"above":true,"limit":30,"back":29.5,"gpio":17,"on":true,"file":"bme280_gpio17.py","program":"rules()\n"})");
        m_helper->told();
        m_bench->openI2cProgram();
        QCOMPARE(m_helper->told(), (QStringList{u"rule"_s, u"sensor"_s}));
        QTRY_COMPARE(m_core.launched().size(), 1);
        QVERIFY(m_core.launched().first().endsWith(u"/bme280_gpio17.py"_s));
    }

    void freePins()
    {
        ready();
        const auto look = [this](int gpio, const QString &mode, const QString &user) {
            m_helper->say(uR"({"event":"pins","pins":{"%1":{"level":0,"mode":"%2","function":"","user":"%3"}}})"_s
                              .arg(QString::number(gpio), mode, user));
        };
        for (int gpio : {4, 17, 18})
            look(gpio, u"input"_s, {});
        for (int gpio : {2, 3, 14})
            look(gpio, u"other"_s, u"kernel"_s);
        const auto gpios = [this] {
            QList<int> gpios;
            for (const QVariant &pin : m_bench->freePins())
                gpios << pin.toMap().value(u"gpio"_s).toInt();
            return gpios;
        };
        QCOMPARE(gpios(), (QList<int>{4, 17, 18}));
        QCOMPARE(m_bench->freePins().at(1).toMap().value(u"number"_s), 11);
        QSignalSpy changed(m_bench.get(), &Bench::freePinsChanged);
        m_helper->say(R"({"event":"pins","pins":{"17":{"level":1,"mode":"input","function":"","user":""}}})");
        QCOMPARE(changed.size(), 0);
        look(18, u"output"_s, u"python3"_s);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(gpios(), (QList<int>{4, 17}));
    }

    void opensASensorsProgram()
    {
        ready();
        m_bench->i2c()->read(118);
        m_helper->say(R"({"event":"sensor","address":118,"sensor":"BME280","file":"read_bme280.py","program":"reads()\n"})");
        m_helper->told();
        m_bench->openI2cProgram();
        QCOMPARE(m_helper->told(), QStringList{u"sensor"_s});
        QTRY_COMPARE(m_core.launched().size(), 1);
        QVERIFY(m_core.launched().first().endsWith(u"/read_bme280.py"_s));
        // Thonny that is open already takes the program, but stays behind.
        QTRY_COMPARE(m_shell.shown, QStringList{u"org.thonny.Thonny.desktop"_s});
        // The page stays as it was, with its program.
        QCOMPARE(m_bench->i2c()->sensorProblem(), u"thonny"_s);
        QCOMPARE(m_bench->i2c()->program(), u"reads()\n"_s);
        QCOMPARE(m_bench->i2c()->address(), 118);
    }

    void thonnyThatIsNotThere_data()
    {
        QTest::addColumn<QString>("error");
        QTest::addColumn<QString>("notice");
        QTest::newRow("not installed") << u"NoSuchApp"_s
                                       << u"Thonny is not installed. You can get it from mFruit Store."_s;
        QTest::newRow("it does not start") << u"Failed"_s << u"Thonny could not be opened."_s;
    }
    void thonnyThatIsNotThere()
    {
        QFETCH(QString, error);
        QFETCH(QString, notice);
        ready();
        m_bench->output(17, true);
        QTRY_COMPARE(m_bench->pins()->mine().size(), 1);
        m_core.reset(error);
        m_bench->openPinProgram(17);
        QTRY_COMPARE(m_bench->notice(), notice);
    }

    void aProgramThatCannotBeSaved()
    {
        Programs::folder = m_folder->filePath(u"file/in the way"_s);
        QFile file(m_folder->filePath(u"file"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        ready();
        m_bench->output(17, true);
        QTRY_COMPARE(m_bench->pins()->mine().size(), 1);
        m_bench->openPinProgram(17);
        QTRY_VERIFY(m_bench->notice().startsWith(u"The program could not be saved"_s));
        QVERIFY(m_core.launched().isEmpty());
    }

    void opensSettings()
    {
        ready();
        m_bench->openSettings();
        QTRY_COMPARE(m_core.launched(), QStringList{u"org.mfruitos.Settings.desktop"_s});
    }

private:
    void make(bool obedient = true)
    {
        m_bench.reset();
        Programs::folder = m_folder->path();
        m_helper = new MockHelper;
        m_helper->setObedient(obedient);
        m_bench = std::make_unique<Bench>(m_helper);
    }

    void ready()
    {
        QTRY_VERIFY(m_helper->starts() > 0);
        if (m_bench->state() != Bench::Ready)
            m_helper->say(R"({"event":"ready"})");
        QTRY_COMPARE(m_bench->state(), Bench::Ready);
    }

    TestBus m_bus{TestBus::Session};
    MockBoard m_board;
    MockCore m_core;
    MockShell m_shell;
    std::unique_ptr<QTemporaryDir> m_folder;
    // The bench has it.
    MockHelper *m_helper = nullptr;
    std::unique_ptr<Bench> m_bench;
};

QTEST_GUILESS_MAIN(TestBench)
#include "tst_bench.moc"
