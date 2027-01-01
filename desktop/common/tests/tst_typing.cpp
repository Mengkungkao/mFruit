// What an app tells the compositor about text being typed, for which the
// on-screen keyboard comes up (TypingRule): only while a text field has the
// keyboard. Against a compositor of the test's own.
#include "mocktyping.h"
#include "typingrule.h"

#include <QGuiApplication>
#include <QInputMethodQueryEvent>
#include <QPainter>
#include <QRasterWindow>
#include <QtTest>

// What has the keyboard in a window: a text field, or a button.
class Item : public QObject
{
public:
    explicit Item(bool field) : m_field(field) {}

    bool event(QEvent *event) override
    {
        if (event->type() != QEvent::InputMethodQuery)
            return QObject::event(event);
        auto *query = static_cast<QInputMethodQueryEvent *>(event);
        if (query->queries() & Qt::ImEnabled)
            query->setValue(Qt::ImEnabled, m_field);
        if (m_field && query->queries() & Qt::ImSurroundingText)
            query->setValue(Qt::ImSurroundingText, QStringLiteral("typed"));
        query->accept();
        return true;
    }

private:
    bool m_field;
};

class Window : public QRasterWindow
{
public:
    QObject *focusObject() const override { return m_item; }
    void giveTo(QObject *item)
    {
        m_item = item;
        Q_EMIT focusObjectChanged(item);
    }

protected:
    void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(0, 0, width(), height(), Qt::white); }

private:
    QObject *m_item = nullptr;
};

class TestTyping : public QObject
{
    Q_OBJECT

public:
    explicit TestTyping(MockTyping *typing) : m_typing(typing) {}

private Q_SLOTS:
    void initTestCase()
    {
        QCOMPARE(QGuiApplication::platformName(), QStringLiteral("wayland"));
        if (!qEnvironmentVariableIsSet("WITHOUT_RULE"))
            TypingRule::install();
    }

    void init()
    {
        m_window = new Window;
        m_window->resize(200, 100);
        m_window->giveTo(&m_button);
        m_window->show();
        QTRY_VERIFY(m_typing->shown());
        m_before = m_typing->timesEnabled();
    }

    void cleanup()
    {
        m_typing->focus(false);
        QTRY_VERIFY(!m_typing->enabled());
        delete m_window;
        QTRY_VERIFY(!m_typing->shown());
    }

    // As Control Centre opens, or an app starts.
    void noTextField_data() { orders(); }
    void noTextField()
    {
        QFETCH(int, order);
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_COMPARE(QGuiApplication::focusWindow(), m_window);
        // Not for a moment either: it would come up, and go.
        QTest::qWait(200);
        QVERIFY(!m_typing->enabled());
        QCOMPARE(m_typing->timesEnabled(), m_before);
        // Whatever Qt tells it of the same thing later.
        QGuiApplication::inputMethod()->update(Qt::ImQueryAll);
        m_window->giveTo(&m_otherButton);
        QTest::qWait(100);
        QCOMPARE(m_typing->timesEnabled(), m_before);
    }

    void aTextField_data() { orders(); }
    void aTextField()
    {
        QFETCH(int, order);
        m_window->giveTo(&m_field);
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_VERIFY(m_typing->enabled());
        QTest::qWait(100);
        QVERIFY(m_typing->enabled());
        QCOMPARE(m_typing->timesEnabled(), m_before + 1);
    }

    // Into a field, out of it, and into it again, in one window.
    void inAndOut_data() { orders(); }
    void inAndOut()
    {
        QFETCH(int, order);
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_COMPARE(QGuiApplication::focusWindow(), m_window);
        QTest::qWait(100);
        for (int i = 1; i <= 3; ++i) {
            m_window->giveTo(&m_field);
            QTRY_VERIFY(m_typing->enabled());
            QCOMPARE(m_typing->timesEnabled(), m_before + i);
            m_window->giveTo(&m_button);
            QTRY_VERIFY(!m_typing->enabled());
        }
        // From one field to the next it stays.
        m_window->giveTo(&m_field);
        QTRY_VERIFY(m_typing->enabled());
        m_window->giveTo(&m_otherField);
        QTest::qWait(100);
        QVERIFY(m_typing->enabled());
        QCOMPARE(m_typing->timesEnabled(), m_before + 4);
    }

    // To another app and back: as it was.
    void awayAndBack_data() { orders(); }
    void awayAndBack()
    {
        QFETCH(int, order);
        m_window->giveTo(&m_field);
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_VERIFY(m_typing->enabled());
        m_typing->focus(false);
        QTRY_VERIFY(!m_typing->enabled());
        QTRY_VERIFY(!QGuiApplication::focusWindow());
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_VERIFY(m_typing->enabled());
        m_typing->focus(false);
        QTRY_VERIFY(!QGuiApplication::focusWindow());
        m_window->giveTo(&m_button);
        const int before = m_typing->timesEnabled();
        m_typing->focus(true, MockTyping::Order(order));
        QTRY_COMPARE(QGuiApplication::focusWindow(), m_window);
        QTest::qWait(200);
        QVERIFY(!m_typing->enabled());
        QCOMPARE(m_typing->timesEnabled(), before);
    }

private:
    static void orders()
    {
        QTest::addColumn<int>("order");
        QTest::newRow("keyboard first") << int(MockTyping::KeyboardFirst);
        QTest::newRow("text first") << int(MockTyping::TextFirst);
    }

    MockTyping *m_typing;
    Window *m_window = nullptr;
    int m_before = 0;
    Item m_button{false};
    Item m_otherButton{false};
    Item m_field{true};
    Item m_otherField{true};
};

int main(int argc, char **argv)
{
    MockTyping typing;
    if (!typing.isValid())
        qFatal("the test's compositor did not start");
    qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_WAYLAND_SHELL_INTEGRATION", "xdg-shell");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    qunsetenv("QT_IM_MODULE");
    qunsetenv("QT_IM_MODULES");
    QGuiApplication app(argc, argv);
    TestTyping test(&typing);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_typing.moc"
