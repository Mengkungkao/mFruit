// mfruit-processing: Processing, which shows what is running on the computer
// and who runs it, and quits an app that hangs. A C++ program; its views are
// QML, in the module MFruit.Processing that the build links into it, drawn
// with the MFruit design tokens and components (the mfruitos-theme package).
//
// There is one Processing window: started again, it comes forward (OneWindow
// in desktop/common).
#include "activity.h"
#include "iconprovider.h"
#include "logging.h"
#include "onewindow.h"
#include "typingrule.h"
#include "waylandwindows.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QWindow>
#include <cstdio>
#include <string_view>
#include <unistd.h>

Q_IMPORT_QML_PLUGIN(MFruit_ProcessingPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // --version and --help print and exit: they need no screen.
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--version" || arg == "-v" || arg == "--help" || arg == "-h" || arg == "--help-all")
            qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    TypingRule::install();
    QGuiApplication::setApplicationName(u"mfruit-processing"_s);
    QGuiApplication::setApplicationDisplayName(u"Processing"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(MFRUITOS_PROCESSING_VERSION));
    QGuiApplication::setOrganizationName(u"mfruitos"_s);
    // The window's Wayland app ID, which the dock matches to the desktop file.
    QGuiApplication::setDesktopFileName(u"org.mfruitos.Processing"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Processing: what is running, and quitting an app that hangs."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    OneWindow one(u"org.mfruitos.Processing"_s, lcProcessing());
    switch (one.claim({})) {
    case OneWindow::First:
        break;
    case OneWindow::PassedOn:
        return 0;
    case OneWindow::NoAnswer:
        std::fprintf(stderr, "mfruit-processing: Processing is open already, and does not answer\n");
        return 1;
    }

    WaylandWindows windows;
    // The session test has a /proc in a folder: its container has no systemd to
    // give each app a unit (tests/test_session_dpkg.py).
    Activity activity(qEnvironmentVariable("MFRUIT_PROCESSING_ROOT", u"/"_s), int(getuid()), &windows);
    QQmlApplicationEngine engine;
    engine.addImageProvider(u"mfruiticon"_s, new IconProvider);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"activity"_s, QVariant::fromValue(&activity)}});
    engine.loadFromModule("MFruit.Processing", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    one.setWindow(window);
    // It fills the screen in mFruit OS, as every app but Settings (labwc's rule
    // in desktop/session). Asked for here, it opens at that size at once.
    window->showMaximized();
    return QGuiApplication::exec();
}
