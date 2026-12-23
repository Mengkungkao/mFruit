// The rules behind Control Centre's Dark Mode (Appearance) and the order of
// the app switcher (recentOrder): which settings mean dark, the GTK theme
// for each, labwc's rc.xml with the theme named, and windows by when they
// were last active. The event that lifts rfkill's block on Bluetooth. And
// the wallpaper's picture kept for the session's splash.
#include "appearance.h"
#include "recency.h"
#include "rfkill.h"
#include "splash.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestControls : public QObject
{
    Q_OBJECT

private:
    static QByteArray themed(const QByteArray &rcxml, const QString &theme)
    {
        const std::optional<QByteArray> out = Appearance::withLabwcTheme(rcxml, theme);
        return out ? *out : QByteArray("(left alone)");
    }

private Q_SLOTS:
    void dark()
    {
        QVERIFY(Appearance::isDark(u"prefer-dark"_s, u"mFruit"_s));
        QVERIFY(Appearance::isDark(u"default"_s, u"mFruit-Dark"_s));
        QVERIFY(!Appearance::isDark(u"default"_s, u"mFruit"_s));
        QVERIFY(!Appearance::isDark(u"prefer-light"_s, u"Adwaita"_s));
    }

    void gtkTheme()
    {
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit"_s, true), u"mFruit-Dark"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit-Dark"_s, false), u"mFruit"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit"_s, false), u"mFruit"_s);
        QCOMPARE(Appearance::gtkThemeFor(QString(), true), u"mFruit-Dark"_s);
        // A theme the person chose stays.
        QCOMPARE(Appearance::gtkThemeFor(u"Adwaita"_s, true), u"Adwaita"_s);
    }

    void labwcNewFile()
    {
        const QByteArray out = themed(QByteArray(), u"mFruit-Dark"_s);
        QVERIFY(out.startsWith("<?xml"));
        QVERIFY(out.contains("<labwc_config>\n  <theme>\n    <name>mFruit-Dark</name>\n  </theme>\n</labwc_config>\n"));
    }

    void labwcNameReplaced()
    {
        const QByteArray in = "<?xml version=\"1.0\"?>\n"
                              "<!-- Mine -->\n"
                              "<labwc_config>\n"
                              "  <core><gap>4</gap></core>\n"
                              "  <theme>\n"
                              "    <name>mFruit</name>\n"
                              "    <cornerRadius>8</cornerRadius>\n"
                              "  </theme>\n"
                              "  <keyboard><keybind key=\"W-t\"><action name=\"Execute\" command=\"a &amp;&amp; b\"/>"
                              "</keybind></keyboard>\n"
                              "</labwc_config>\n";
        const QByteArray out = themed(in, u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<name>mFruit-Dark</name>"), out.constData());
        QVERIFY(!out.contains("<name>mFruit</name>"));
        // The rest stays: comments, other settings, escaped text.
        QVERIFY(out.contains("<!-- Mine -->"));
        QVERIFY(out.contains("<gap>4</gap>"));
        QVERIFY(out.contains("<cornerRadius>8</cornerRadius>"));
        QVERIFY2(out.contains("command=\"a &amp;&amp; b\""), out.constData());
        // And back.
        QVERIFY(themed(out, u"mFruit"_s).contains("<name>mFruit</name>"));
        // Already so: the very same bytes.
        QCOMPARE(themed(in, u"mFruit"_s), in);
    }

    void labwcThemeAdded()
    {
        // No theme yet: one goes first in the file.
        QByteArray out = themed("<labwc_config>\n  <core><gap>4</gap></core>\n</labwc_config>\n", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<labwc_config>\n  <theme>\n    <name>mFruit-Dark</name>\n  </theme>\n  <core>"),
                 out.constData());
        // A theme with no name: the name goes in it.
        out = themed("<labwc_config><theme><cornerRadius>8</cornerRadius></theme></labwc_config>", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<theme><cornerRadius>8</cornerRadius><name>mFruit-Dark</name></theme>"),
                 out.constData());
        // The name as an attribute.
        out = themed("<labwc_config><theme name=\"mFruit\"/></labwc_config>", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<theme name=\"mFruit-Dark\"/>"), out.constData());
    }

    void labwcLeftAlone()
    {
        // Another theme, chosen by the person.
        QCOMPARE(themed("<labwc_config><theme><name>Nightmare</name></theme></labwc_config>", u"mFruit-Dark"_s),
                 QByteArray("(left alone)"));
        QCOMPARE(themed("<labwc_config><theme name=\"Nightmare\"/></labwc_config>", u"mFruit"_s),
                 QByteArray("(left alone)"));
        // Not XML.
        QCOMPARE(themed("<labwc_config><theme>", u"mFruit-Dark"_s), QByteArray("(left alone)"));
    }

    void labwcPath()
    {
        QTemporaryDir dir;
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QCOMPARE(Appearance::labwcConfigPath(), dir.path() + u"/labwc/rc.xml"_s);
    }

    void rfkillUnblock()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"rfkill"_s);
        QFile device(path);
        QVERIFY(device.open(QIODevice::WriteOnly));
        device.close();
        qputenv("MFRUIT_RFKILL_DEVICE", QFile::encodeName(path));
        QCOMPARE(rfkill::devicePath(), path);
        QCOMPARE(rfkill::unblock(rfkill::Bluetooth), QString());
        QVERIFY(device.open(QIODevice::ReadOnly));
        // Index 0, Bluetooth (2), every radio of the type (3), soft block
        // off, hard block 0: struct rfkill_event as the first kernels had it.
        QCOMPARE(device.readAll(), QByteArray("\0\0\0\0\x02\x03\0\0", 8));
        // A device that cannot be opened: the path and why.
        const QString missing = dir.filePath(u"none/rfkill"_s);
        qputenv("MFRUIT_RFKILL_DEVICE", QFile::encodeName(missing));
        const QString error = rfkill::unblock(rfkill::Bluetooth);
        QVERIFY2(error.startsWith(missing + u": "_s), qPrintable(error));
        qunsetenv("MFRUIT_RFKILL_DEVICE");
        QCOMPARE(rfkill::devicePath(), u"/dev/rfkill"_s);
    }

    void splashPicture()
    {
        QTemporaryDir dir;
        qputenv("XDG_CACHE_HOME", dir.path().toUtf8());
        const QString path = dir.path() + u"/mfruitos/wallpaper.png"_s;
        QCOMPARE(Splash::picturePath(), path);

        // Written opaque, its folder made.
        QImage picture(64, 40, QImage::Format_ARGB32_Premultiplied);
        picture.fill(QColor(30, 120, 240));
        QVERIFY(Splash::write(picture, path));
        const QImage saved(path);
        QCOMPARE(saved.size(), QSize(64, 40));
        QVERIFY(!saved.hasAlphaChannel());
        QCOMPARE(saved.pixelColor(10, 10), QColor(30, 120, 240));

        // The same picture again: the file is left as it is.
        const QDateTime old = QDateTime::currentDateTimeUtc().addDays(-3);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(old, QFileDevice::FileModificationTime));
        file.close();
        QVERIFY(Splash::write(picture, path));
        QCOMPARE(QFileInfo(path).lastModified().toUTC().toSecsSinceEpoch(), old.toSecsSinceEpoch());

        // Another picture replaces it.
        picture.fill(QColor(240, 240, 245));
        QVERIFY(Splash::write(picture, path));
        QVERIFY(QFileInfo(path).lastModified().toUTC() > old);
        QCOMPARE(QImage(path).pixelColor(10, 10), QColor(240, 240, 245));

        QVERIFY(!Splash::write(QImage(), path));
        qunsetenv("XDG_CACHE_HOME");
    }

    void switcherOrder()
    {
        // Most recently active first, then those never seen active, newest
        // first.
        QCOMPARE(recentOrder({{1, 0}, {2, 5}, {3, 9}, {4, 0}, {5, 2}}), (QList<int>{3, 2, 5, 4, 1}));
        QCOMPARE(recentOrder({}), QList<int>());
        QCOMPARE(recentOrder({{7, 0}}), QList<int>{7});
    }
};

QTEST_GUILESS_MAIN(TestControls)
#include "tst_controls.moc"
