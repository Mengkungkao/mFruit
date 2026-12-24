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
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        const QList<std::pair<const char *, const char *>> apps = {
            {"Alder", "Development;"}, {"Birch", "Graphics;Photography;"}, {"Cedar", "Graphics;Viewer;"},
            {"Elm", "Office;"},        {"Fir", "Game;"},                   {"Hazel", "Education;"},
            {"Maple", "Network;"},     {"Oak", "AudioVideo;"},
        };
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

private:
    QTemporaryDir m_root;
};

QUICK_TEST_MAIN_WITH_SETUP(shell, Setup)
#include "tst_qml.moc"
