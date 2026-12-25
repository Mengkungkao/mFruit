// How the desktop looks, against GNOME's settings in memory and folders of
// the tests' own (MockLook), and the copy of the person's own picture.
#include "appearancesettings.h"
#include "mocklook.h"
#include "ownpicture.h"

#include <QAbstractItemModelTester>
#include <QColorSpace>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QImageWriter>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
QStringList names(const Wallpapers *wallpapers)
{
    QStringList list;
    for (int i = 0; i < wallpapers->rowCount(); ++i)
        list << wallpapers->data(wallpapers->index(i), Wallpapers::NameRole).toString();
    return list;
}

QString current(const Wallpapers *wallpapers)
{
    QStringList list;
    for (int i = 0; i < wallpapers->rowCount(); ++i) {
        if (wallpapers->data(wallpapers->index(i), Wallpapers::CurrentRole).toBool())
            list << wallpapers->data(wallpapers->index(i), Wallpapers::IdRole).toString();
    }
    return list.join(u'+');
}
} // namespace

class TestAppearance : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();

    void lightAndDark();
    void accent();
    void changedElsewhere();
    void wallpapers();
    void choosesAWallpaper();
    void aPictureFromElsewhere();
    void choosesAPicture();
    void anotherPictureTakesItsPlace();
    void theCopyIsOfferedAgain();
    void notAPicture();
    void somethingElseIsChosenMeanwhile();
    void settingsClosesMeanwhile();
    void theFileChooser();

    void keepsItsSize();
    void scalesALargeOne();
    void turnsItUpright();
    void keepsWhatIsTransparent();
    void drawsAnSvgLarge();
    void coloursAsOnTheScreen();
    void cannotSave();

private:
    // A picture of the test's, in its own colour.
    QString write(const QString &name, QSize size, Qt::GlobalColor colour = Qt::blue);
    // Waits for the copy.
    static void waitFor(AppearanceSettings &settings);

    MockLook m_look;
};

void TestAppearance::init()
{
    m_look.reset();
}

QString TestAppearance::write(const QString &name, QSize size, Qt::GlobalColor colour)
{
    const QString file = m_look.folder() + u'/' + name;
    QImage image(size, QImage::Format_RGB32);
    image.fill(colour);
    if (!image.save(file))
        qFatal("cannot write %s", qPrintable(file));
    return file;
}

void TestAppearance::waitFor(AppearanceSettings &settings)
{
    QVERIFY(settings.busy());
    QTRY_VERIFY(!settings.busy());
}

void TestAppearance::lightAndDark()
{
    AppearanceSettings settings;
    QVERIFY(settings.available());
    QVERIFY(!settings.dark());
    QCOMPARE(settings.summary(), u"Light"_s);
    QSignalSpy changed(&settings, &AppearanceSettings::changed);
    settings.setDark(true);
    QTRY_COMPARE(changed.count(), 1);
    QVERIFY(settings.dark());
    QVERIFY(m_look.dark());
    QCOMPARE(settings.summary(), u"Dark"_s);
    settings.setDark(false);
    QVERIFY(!m_look.dark());
}

void TestAppearance::accent()
{
    AppearanceSettings settings;
    QCOMPARE(settings.accent(), u"orange"_s);
    QSignalSpy failed(&settings, &AppearanceSettings::failed);
    settings.setAccent(u"blue"_s);
    QCOMPARE(m_look.accent(), u"blue"_s);
    QCOMPARE(settings.accent(), u"blue"_s);
    QCOMPARE(failed.count(), 0);
    // One that GNOME does not know changes nothing, and is said.
    settings.setAccent(u"beige"_s);
    QCOMPARE(settings.accent(), u"blue"_s);
    QCOMPARE(failed.count(), 1);
}

void TestAppearance::changedElsewhere()
{
    AppearanceSettings settings;
    QSignalSpy changed(&settings, &AppearanceSettings::changed);
    // Control Centre's Dark Mode, or gsettings.
    m_look.setDark(true);
    QTRY_VERIFY(!changed.isEmpty());
    QVERIFY(settings.dark());
    m_look.setWallpaper(m_look.drawing(u"hills-light.svg"_s), m_look.drawing(u"hills-dark.svg"_s));
    QTRY_COMPARE(current(settings.wallpapers()), u"hills"_s);
}

void TestAppearance::wallpapers()
{
    AppearanceSettings settings;
    const Wallpapers *wallpapers = settings.wallpapers();
    QAbstractItemModelTester tester(settings.wallpapers());
    QCOMPARE(names(wallpapers), (QStringList{u"Accent"_s, u"Citrus"_s, u"Hills"_s}));
    QCOMPARE(current(wallpapers), u"accent"_s);
    const QModelIndex gradient = wallpapers->index(0);
    QVERIFY(wallpapers->data(gradient, Wallpapers::LightRole).toUrl().isEmpty());
    const QModelIndex hills = wallpapers->index(2);
    QCOMPARE(wallpapers->data(hills, Wallpapers::IdRole).toString(), u"hills"_s);
    QCOMPARE(wallpapers->data(hills, Wallpapers::LightRole).toUrl(), m_look.drawing(u"hills-light.svg"_s));
    QCOMPARE(wallpapers->data(hills, Wallpapers::DarkRole).toUrl(), m_look.drawing(u"hills-dark.svg"_s));
}

void TestAppearance::choosesAWallpaper()
{
    AppearanceSettings settings;
    QAbstractItemModelTester tester(settings.wallpapers());
    settings.chooseWallpaper(u"citrus"_s);
    QCOMPARE(m_look.wallpaper(false), m_look.drawing(u"citrus-light.svg"_s));
    QCOMPARE(m_look.wallpaper(true), m_look.drawing(u"citrus-dark.svg"_s));
    QTRY_COMPARE(current(settings.wallpapers()), u"citrus"_s);
    QCOMPARE(settings.lightWallpaper(), m_look.drawing(u"citrus-light.svg"_s));
    settings.chooseWallpaper(u"accent"_s);
    QVERIFY(m_look.wallpaper(false).isEmpty());
    QVERIFY(m_look.wallpaper(true).isEmpty());
    QTRY_COMPARE(current(settings.wallpapers()), u"accent"_s);
}

void TestAppearance::aPictureFromElsewhere()
{
    // Set with gsettings, or by another app: it is the person's picture, and
    // it is not copied.
    m_look.setWallpaper(m_look.picture(u"photo.png"_s), m_look.picture(u"photo.png"_s));
    AppearanceSettings settings;
    QCOMPARE(names(settings.wallpapers()),
             (QStringList{u"Accent"_s, u"Citrus"_s, u"Hills"_s, u"Your Picture"_s}));
    QCOMPARE(current(settings.wallpapers()), u"picture"_s);
    QCOMPARE(settings.wallpapers()->choices().last().light, m_look.picture(u"photo.png"_s));
    QVERIFY(m_look.copies().isEmpty());
}

void TestAppearance::choosesAPicture()
{
    AppearanceSettings settings;
    QAbstractItemModelTester tester(settings.wallpapers());
    QSignalSpy failed(&settings, &AppearanceSettings::failed);
    settings.choosePicture(m_look.picture(u"photo.png"_s));
    waitFor(settings);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(m_look.copies().size(), 1);
    const QString copy = AppearanceSettings::ownFolder() + u'/' + m_look.copies().first();
    QCOMPARE(m_look.wallpaper(false), QUrl::fromLocalFile(copy));
    QCOMPARE(m_look.wallpaper(true), QUrl::fromLocalFile(copy));
    QCOMPARE(QImage(copy).size(), QSize(400, 300));
    QTRY_COMPARE(current(settings.wallpapers()), u"picture"_s);
    // The person's own file is as it was.
    QVERIFY(QFile::exists(m_look.picture(u"photo.png"_s).toLocalFile()));
}

void TestAppearance::anotherPictureTakesItsPlace()
{
    AppearanceSettings settings;
    settings.choosePicture(m_look.picture(u"photo.png"_s));
    waitFor(settings);
    const QUrl first = m_look.wallpaper(false);
    settings.choosePicture(QUrl::fromLocalFile(write(u"blue.png"_s, {300, 200})));
    waitFor(settings);
    // Under a name of its own, so that the shell sees that it is another,
    // and the first copy is gone.
    QVERIFY(m_look.wallpaper(false) != first);
    QVERIFY(!QFile::exists(first.toLocalFile()));
    QCOMPARE(m_look.copies().size(), 1);
    QCOMPARE(QImage(m_look.wallpaper(true).toLocalFile()).size(), QSize(300, 200));
}

void TestAppearance::theCopyIsOfferedAgain()
{
    QUrl copy;
    {
        AppearanceSettings settings;
        settings.choosePicture(m_look.picture(u"photo.png"_s));
        waitFor(settings);
        copy = m_look.wallpaper(false);
        settings.chooseWallpaper(u"hills"_s);
    }
    AppearanceSettings settings;
    QCOMPARE(names(settings.wallpapers()).last(), u"Your Picture"_s);
    QCOMPARE(current(settings.wallpapers()), u"hills"_s);
    settings.chooseWallpaper(u"picture"_s);
    QCOMPARE(m_look.wallpaper(false), copy);
    QCOMPARE(m_look.wallpaper(true), copy);
}

void TestAppearance::notAPicture()
{
    AppearanceSettings settings;
    QSignalSpy failed(&settings, &AppearanceSettings::failed);
    settings.chooseWallpaper(u"hills"_s);
    settings.choosePicture(m_look.picture(u"text.png"_s));
    waitFor(settings);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().first().toString(), u"Settings cannot read “text.png”. It may be damaged, or not a "
                                                 "picture."_s);
    // All as it was, and nothing left behind.
    QCOMPARE(m_look.wallpaper(false), m_look.drawing(u"hills-light.svg"_s));
    QVERIFY(m_look.copies().isEmpty());
    // A file that has gone, and one that is not on this computer.
    settings.choosePicture(m_look.picture(u"gone.png"_s));
    waitFor(settings);
    QCOMPARE(failed.count(), 2);
    settings.choosePicture(QUrl(u"sftp://pi/photo.png"_s));
    QVERIFY(!settings.busy());
    QCOMPARE(failed.count(), 3);
}

void TestAppearance::somethingElseIsChosenMeanwhile()
{
    AppearanceSettings settings;
    settings.choosePicture(m_look.picture(u"photo.png"_s));
    settings.chooseWallpaper(u"hills"_s);
    waitFor(settings);
    // The last choice counts.
    QCOMPARE(m_look.wallpaper(false), m_look.drawing(u"hills-light.svg"_s));
    QVERIFY(m_look.copies().isEmpty());
}

void TestAppearance::settingsClosesMeanwhile()
{
    {
        AppearanceSettings settings;
        settings.choosePicture(m_look.picture(u"photo.png"_s));
        QVERIFY(settings.busy());
    }
    QCOMPARE(m_look.copies().size(), 1);
    QCOMPARE(m_look.wallpaper(false).fileName(), m_look.copies().first());
}

void TestAppearance::theFileChooser()
{
    AppearanceSettings settings;
    QCOMPARE(settings.nameFilters().size(), 1);
    const QString filter = settings.nameFilters().first();
    QVERIFY2(filter.startsWith(u"Pictures ("_s), qPrintable(filter));
    // As cameras name them too.
    for (const QString &pattern : {u"*.jpg"_s, u"*.JPG"_s, u"*.jpeg"_s, u"*.png"_s, u"*.PNG"_s})
        QVERIFY2(filter.contains(pattern), qPrintable(pattern));
    QVERIFY(!filter.contains(u"pdf"_s));
    // The first of Pictures, Downloads and the home folder that is there.
    const QUrl folder = settings.startFolder();
    QVERIFY(folder.isLocalFile());
    QVERIFY(QFileInfo(folder.toLocalFile()).isDir());
}

void TestAppearance::keepsItsSize()
{
    QTemporaryDir folder;
    const OwnPicture::Kept kept = OwnPicture::keep(write(u"small.jpg"_s, {640, 480}), folder.path(), 1920);
    QVERIFY2(kept.problem.isEmpty(), qPrintable(kept.problem));
    QCOMPARE(QFileInfo(kept.file).suffix(), u"jpg"_s);
    QCOMPARE(QImage(kept.file).size(), QSize(640, 480));
    QCOMPARE(OwnPicture::copies(folder.path()), QStringList{kept.file});
}

void TestAppearance::scalesALargeOne()
{
    QTemporaryDir folder;
    // It covers a screen of 1000 pixels, upright or on its side.
    OwnPicture::Kept kept = OwnPicture::keep(write(u"large.jpg"_s, {4000, 3000}), folder.path(), 1000);
    QCOMPARE(QImage(kept.file).size(), QSize(1333, 1000));
    kept = OwnPicture::keep(write(u"tall.png"_s, {1500, 6000}), folder.path(), 1000);
    QCOMPARE(QImage(kept.file).size(), QSize(1000, 4000));
}

void TestAppearance::turnsItUpright()
{
    // As a phone held upright saves it: on its side, with a note.
    const QString file = m_look.folder() + u"/phone.jpg"_s;
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::red);
    image.setPixelColor(0, 0, Qt::red);
    for (int y = 0; y < 300; ++y) {
        for (int x = 0; x < 200; ++x)
            image.setPixelColor(x, y, Qt::blue);
    }
    QImageWriter writer(file, "jpg");
    writer.setTransformation(QImageIOHandler::TransformationRotate90);
    QVERIFY(writer.write(image));
    QTemporaryDir folder;
    const OwnPicture::Kept kept = OwnPicture::keep(file, folder.path(), 200);
    QImageReader reader(kept.file);
    QCOMPARE(reader.transformation(), QImageIOHandler::TransformationNone);
    const QImage upright = reader.read();
    QCOMPARE(upright.size(), QSize(200, 267));
    // Turned right: its left half is on top.
    QVERIFY(upright.pixelColor(100, 40).blue() > 200);
    QVERIFY(upright.pixelColor(100, 220).red() > 200);
}

void TestAppearance::keepsWhatIsTransparent()
{
    const QString file = m_look.folder() + u"/clear.png"_s;
    QImage image(100, 100, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QVERIFY(image.save(file));
    QTemporaryDir folder;
    const OwnPicture::Kept kept = OwnPicture::keep(file, folder.path(), 1920);
    QCOMPARE(QFileInfo(kept.file).suffix(), u"png"_s);
    QCOMPARE(QImage(kept.file).pixelColor(50, 50).alpha(), 0);
}

void TestAppearance::drawsAnSvgLarge()
{
    if (!QImageReader::supportedImageFormats().contains("svg"))
        QSKIP("needs Qt's SVG plugin");
    // It has no size of its own to keep.
    const QString file = m_look.folder() + u"/drawing.svg"_s;
    QFile out(file);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"20\">"
              "<rect width=\"40\" height=\"20\" fill=\"#ff0000\"/></svg>\n");
    out.close();
    QTemporaryDir folder;
    const OwnPicture::Kept kept = OwnPicture::keep(file, folder.path(), 500);
    QCOMPARE(QImage(kept.file).size(), QSize(1000, 500));
}

void TestAppearance::coloursAsOnTheScreen()
{
    // A phone's wide colours: the shell shows them as if they were sRGB.
    const QString file = m_look.folder() + u"/wide.png"_s;
    QImage image(20, 20, QImage::Format_RGB32);
    image.fill(QColor(200, 100, 50));
    image.setColorSpace(QColorSpace::DisplayP3);
    QVERIFY(image.save(file));
    QTemporaryDir folder;
    const QColor kept = QImage(OwnPicture::keep(file, folder.path(), 1920).file).pixelColor(10, 10);
    QVERIFY2(kept.red() > 210, qPrintable(kept.name()));
}

void TestAppearance::cannotSave()
{
    // The folder cannot be made: a file is in its way.
    const QString inTheWay = write(u"way.png"_s, {10, 10});
    const OwnPicture::Kept kept = OwnPicture::keep(inTheWay, inTheWay + u"/wallpapers"_s, 1920);
    QVERIFY(kept.file.isEmpty());
    QCOMPARE(kept.problem, u"Settings cannot save a copy of “way.png”. The disk may be full."_s);
}

int main(int argc, char *argv[])
{
    MockLook::isolate();
    QGuiApplication app(argc, argv);
    TestAppearance test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_appearance.moc"
