// The shell's panels driven with the mouse and the keyboard, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The setup gives them apps of their
// own before Apps first reads any: .desktop files in a temporary folder that
// XDG_DATA_DIRS names, the first with an icon, and a home of their own for
// the saved layout and state. The apps run `true`, with no systemd scope. No session bus: the
// notification server must not take the name from the desktop running the
// tests.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtQuickTest>

using namespace Qt::StringLiterals;

class Setup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void applicationAvailable()
    {
        const QString root = m_root.path();
        qputenv("XDG_DATA_HOME", (root + u"/home/share"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", (root + u"/usr/share"_s).toUtf8());
        qputenv("XDG_CONFIG_HOME", (root + u"/home/config"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", (root + u"/etc/xdg"_s).toUtf8());
        qputenv("XDG_RUNTIME_DIR", root.toUtf8());
        qputenv("XDG_STATE_HOME", (root + u"/home/state"_s).toUtf8());
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
        // Nor the screens of the desktop running the tests.
        qputenv("WAYLAND_DISPLAY", "none-for-the-tests");
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        const QList<std::pair<const char *, const char *>> apps = {
            {"Alder", "Development;"}, {"Birch", "Graphics;Photography;"}, {"Cedar", "Graphics;Viewer;"},
            {"Elm", "Office;"},        {"Fir", "Game;"},                   {"Hazel", "Education;"},
            {"Maple", "Network;"},     {"Oak", "AudioVideo;"},
        };
        // GNOME's settings are the test's own, in memory.
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
        qunsetenv("LABWC_PID");
        // Pictures for the wallpaper, and a file that is none.
        for (const auto &[name, width, colour] : {std::tuple(u"red"_s, 200, Qt::red), {u"large"_s, 1600, Qt::blue}, {u"later"_s, 1200, Qt::blue}}) {
            QImage picture(width, width / 2, QImage::Format_RGB32);
            picture.fill(colour);
            if (!picture.save(root + u'/' + name + u".png"_s))
                qFatal("cannot write a picture");
        }
        QFile text(root + u"/text.png"_s);
        if (!text.open(QIODevice::WriteOnly) || text.write("No picture.\n") < 0)
            qFatal("cannot write %s", qPrintable(text.fileName()));
        QDir().mkpath(root + u"/usr/share/applications"_s);
        const QString picture = root + u"/usr/share/alder.png"_s;
        QImage image(128, 128, QImage::Format_ARGB32);
        image.fill(Qt::darkGreen);
        if (!image.save(picture))
            qFatal("cannot write %s", qPrintable(picture));
        for (const auto &[name, categories] : apps) {
            QFile file(root + u"/usr/share/applications/"_s + QString::fromLatin1(name).toLower() + u".desktop"_s);
            if (!file.open(QIODevice::WriteOnly))
                qFatal("cannot write %s", qPrintable(file.fileName()));
            file.write("[Desktop Entry]\nType=Application\nExec=true\nName=" + QByteArray(name) + "\nCategories="
                       + QByteArray(categories) + "\n"
                       + (qstrcmp(name, "Alder") == 0 ? "Icon=" + picture.toUtf8() + "\n" : QByteArray()));
        }
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(u"pictures"_s, QUrl::fromLocalFile(m_root.path()).toString());
    }

private:
    QTemporaryDir m_root;
};

QUICK_TEST_MAIN_WITH_SETUP(shell, Setup)
#include "tst_qml.moc"
