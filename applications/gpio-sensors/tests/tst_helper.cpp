// The helper's process: the real one, on GPIO Zero's mock pins. Skipped where
// Python has no GPIO Zero.
#include "helper.h"

#include <QJsonArray>
#include <QFileInfo>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <memory>

using namespace Qt::StringLiterals;

class TestHelper : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        const QString python = qEnvironmentVariable("MFRUIT_TEST_PYTHON", u"/usr/bin/python3"_s);
        if (QProcess::execute(python, {u"-c"_s, u"import gpiozero, smbus2, bme280"_s}) != 0)
            QSKIP("needs GPIO Zero, smbus2 and bme280");
        QVERIFY(m_folder.isValid());
        tool(u"pinctrl"_s, "echo '17: ip    pd | lo // GPIO17 = input'\n");
        tool(u"i2cdetect"_s, "exit 1\n");
        qputenv("GPIOZERO_PIN_FACTORY", "mock");
        qputenv("MFRUIT_GPIO_TOOLS", m_folder.path().toUtf8());
        qputenv("XDG_RUNTIME_DIR", m_folder.path().toUtf8());
        Helper::command = {python, u"-I"_s, QStringLiteral(HELPER)};
    }

    void talks()
    {
        Helper helper;
        QSignalSpy said(&helper, &Helper::said);
        QSignalSpy ended(&helper, &Helper::ended);
        helper.start();
        QTRY_VERIFY_WITH_TIMEOUT(heard(said, u"ready"_s), 20000);
        helper.tell({{u"do"_s, u"output"_s}, {u"gpio"_s, 17}, {u"on"_s, true}});
        helper.tell({{u"do"_s, u"watch"_s}, {u"gpios"_s, QJsonArray{17}}});
        QTRY_VERIFY(heard(said, u"pin"_s));
        QTRY_VERIFY(heard(said, u"pins"_s));
        QVERIFY(ended.isEmpty());
    }

    // Its input closes, and it goes, without being killed.
    void endsWithTheApp()
    {
        qint64 pid = 0;
        {
            Helper helper;
            QSignalSpy said(&helper, &Helper::said);
            QSignalSpy ended(&helper, &Helper::ended);
            helper.start();
            QTRY_VERIFY_WITH_TIMEOUT(heard(said, u"ready"_s), 20000);
            pid = helper.processId();
            QVERIFY(pid > 0);
            helper.stop();
            QCOMPARE(helper.exitCode(), 0);
            QVERIFY(ended.isEmpty());
        }
        QVERIFY(::kill(pid_t(pid), 0) != 0);
    }

    void saysWhenItCrashes()
    {
        Helper helper;
        QSignalSpy said(&helper, &Helper::said);
        QSignalSpy ended(&helper, &Helper::ended);
        helper.start();
        QTRY_VERIFY_WITH_TIMEOUT(heard(said, u"ready"_s), 20000);
        ::kill(pid_t(helper.processId()), SIGKILL);
        QTRY_COMPARE(ended.size(), 1);
        // And can be started again.
        said.clear();
        helper.start();
        QTRY_VERIFY_WITH_TIMEOUT(heard(said, u"ready"_s), 20000);
    }

    void saysWhenItIsNotThere()
    {
        const QStringList command = std::exchange(Helper::command, {u"/nonexistent/python"_s});
        Helper helper;
        QSignalSpy ended(&helper, &Helper::ended);
        helper.start();
        QTRY_COMPARE(ended.size(), 1);
        QVERIFY(!ended.first().first().toString().isEmpty());
        // To nobody.
        helper.tell({{u"do"_s, u"scan"_s}});
        Helper::command = command;
    }

private:
    void tool(const QString &name, const QByteArray &does)
    {
        QFile file(m_folder.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\n" + does);
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    static bool heard(const QSignalSpy &said, const QString &event)
    {
        return std::any_of(said.cbegin(), said.cend(), [&](const QVariantList &line) {
            return line.first().toJsonObject().value(u"event").toString() == event;
        });
    }

    QTemporaryDir m_folder;
};

QTEST_GUILESS_MAIN(TestHelper)
#include "tst_helper.moc"
