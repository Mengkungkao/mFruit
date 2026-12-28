// mfruit-store-password: what sudo runs (SUDO_ASKPASS) for the scripts of
// Pi-Apps. Writes the password to its standard output, which is sudo's alone,
// and ends with 0; or with 3 when it was put away, and 1 without a window.
#include "passwordwindow.h"

#include <QGuiApplication>
#include <QQmlExtensionPlugin>

#include <cstdio>

Q_IMPORT_QML_PLUGIN(MFruit_StorePasswordPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"mfruit-store-password"_s);
    QGuiApplication::setApplicationDisplayName(u"mFruit Store"_s);
    // In the dock it is mFruit Store's.
    QGuiApplication::setDesktopFileName(u"org.mfruitos.Store"_s);
    PasswordWindow window(qEnvironmentVariable("MFRUIT_PI_APPS_APP"),
                          qEnvironmentVariable("MFRUIT_PI_APPS_ACTION") != "uninstall"_L1,
                          qEnvironmentVariableIsSet("MFRUIT_PI_APPS_AGAIN"));
    if (window.window() == nullptr)
        return 1;
    QObject::connect(&window, &PasswordWindow::answered, &app, [](const QString &password) {
        const QByteArray line = password.toUtf8() + '\n';
        const bool written = std::fwrite(line.constData(), 1, line.size(), stdout) == size_t(line.size())
                             && std::fflush(stdout) == 0;
        QCoreApplication::exit(written ? 0 : 1);
    });
    QObject::connect(&window, &PasswordWindow::cancelled, &app, [] { QCoreApplication::exit(3); });
    return QGuiApplication::exec();
}
