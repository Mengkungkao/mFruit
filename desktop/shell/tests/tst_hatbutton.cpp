// The HAT's button: what is a click and what is holding it, from a pipe with
// the kernel's events in place of the button.
#include "hatbutton.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class TestHatButton : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_path;
    int m_fd = -1;

    void make()
    {
        QCOMPARE(::mkfifo(QFile::encodeName(m_path).constData(), 0600), 0);
        m_fd = ::open(QFile::encodeName(m_path).constData(), O_RDWR | O_CLOEXEC);
        QVERIFY(m_fd >= 0);
    }
    void send(int type, int code, int value, qint64 milliseconds)
    {
        input_event event = {};
        event.input_event_sec = milliseconds / 1000;
        event.input_event_usec = milliseconds % 1000 * 1000;
        event.type = quint16(type);
        event.code = quint16(code);
        event.value = value;
        QCOMPARE(::write(m_fd, &event, sizeof event), ssize_t(sizeof event));
    }
    void key(bool down, qint64 milliseconds)
    {
        send(EV_KEY, BTN_0, down, milliseconds);
        send(EV_SYN, SYN_REPORT, 0, milliseconds);
    }

private Q_SLOTS:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_path = m_dir->filePath(u"button"_s);
        m_fd = -1;
    }
    void cleanup()
    {
        if (m_fd >= 0)
            ::close(m_fd);
    }

    void aClick()
    {
        make();
        HatButton button(m_path);
        QVERIFY(button.available());
        QSignalSpy pressed(&button, &HatButton::pressed), clicked(&button, &HatButton::clicked),
            held(&button, &HatButton::held);
        key(true, 1000);
        QTRY_COMPARE(pressed.count(), 1);
        QCOMPARE(clicked.count(), 0);
        key(false, 1200);
        QTRY_COMPARE(clicked.count(), 1);
        // One that bounces is two; the kernel's driver takes care of that.
        QTest::qWait(HatButton::holdTime + 200);
        QCOMPARE(held.count(), 0);
        QCOMPARE(pressed.count(), 1);
    }

    void holdingIt()
    {
        make();
        HatButton button(m_path);
        QSignalSpy clicked(&button, &HatButton::clicked), held(&button, &HatButton::held);
        key(true, 1000);
        QTest::qWait(HatButton::holdTime - 500);
        QCOMPARE(held.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(held.count(), 1, 1500);
        // Letting go of it is no click.
        key(false, 9000);
        QTest::qWait(100);
        QCOMPARE(clicked.count(), 0);
        QCOMPARE(held.count(), 1);
    }

    void heldWhileTheShellWasBusy()
    {
        make();
        HatButton button(m_path);
        QSignalSpy clicked(&button, &HatButton::clicked), held(&button, &HatButton::held);
        key(true, 1000);
        key(false, 1000 + HatButton::holdTime);
        QTRY_COMPARE(held.count(), 1);
        QCOMPARE(clicked.count(), 0);
    }

    void swallowed()
    {
        make();
        HatButton button(m_path);
        connect(&button, &HatButton::pressed, &button, &HatButton::swallow);
        QSignalSpy pressed(&button, &HatButton::pressed), clicked(&button, &HatButton::clicked),
            held(&button, &HatButton::held);
        key(true, 1000);
        QTRY_COMPARE(pressed.count(), 1);
        QTest::qWait(HatButton::holdTime + 200);
        key(false, 5000);
        QTest::qWait(100);
        QCOMPARE(clicked.count() + held.count(), 0);
        // Only that one.
        button.disconnect(&button);
        key(true, 6000);
        key(false, 6100);
        QTRY_COMPARE(clicked.count(), 1);
    }

    void downAsTheShellStartsOrEventsLost()
    {
        make();
        HatButton button(m_path);
        QSignalSpy pressed(&button, &HatButton::pressed), clicked(&button, &HatButton::clicked);
        key(false, 1000);
        key(true, 2000);
        send(EV_SYN, SYN_DROPPED, 0, 2100);
        key(false, 2200);
        QTRY_COMPARE(pressed.count(), 1);
        QTest::qWait(100);
        QCOMPARE(clicked.count(), 0);
    }

    void itComesALittleLater()
    {
        HatButton button(m_path);
        QVERIFY(!button.available());
        make();
        QTRY_VERIFY_WITH_TIMEOUT(button.available(), HatButton::lookAgain + 1000);
        QSignalSpy clicked(&button, &HatButton::clicked);
        key(true, 1000);
        key(false, 1100);
        QTRY_COMPARE(clicked.count(), 1);
    }

    void itGoesAndComesBack()
    {
        make();
        HatButton button(m_path);
        QVERIFY(QFile::remove(m_path));
        ::close(m_fd);
        m_fd = -1;
        QTest::ignoreMessage(QtWarningMsg, "button: it has gone");
        QTRY_VERIFY(!button.available());
        make();
        QTRY_VERIFY_WITH_TIMEOUT(button.available(), HatButton::lookAgain + 1000);
    }
};

QTEST_GUILESS_MAIN(TestHatButton)
#include "tst_hatbutton.moc"
