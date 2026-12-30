// mfruit-gpio: GPIO & Sensors. A C++ program; its views are QML, in the module
// MFruit.Gpio that the build links into it, drawn with the MFruit design
// tokens and components (the mfruitos-theme package). Its helper in Python
// (helper/) has the pins.
//
//     mfruit-gpio           the pins of the header
//     mfruit-gpio sensors   the sensors on I2C
//
// There is one window: started again, it comes forward (OneWindow in
// desktop/common). When it is closed, the pins it switched on go off.
#include "bench.h"
#include "logging.h"
#include "onewindow.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QWindow>
#include <cstdio>
#include <string_view>

Q_IMPORT_QML_PLUGIN(MFruit_GpioPlugin)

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
    QGuiApplication::setApplicationName(u"mfruit-gpio"_s);
    QGuiApplication::setApplicationDisplayName(u"GPIO & Sensors"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(MFRUITOS_GPIO_VERSION));
    QGuiApplication::setOrganizationName(u"mfruitos"_s);
    // The window's Wayland app ID, which the dock matches to the desktop file.
    QGuiApplication::setDesktopFileName(u"org.mfruitos.Gpio"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"GPIO & Sensors: the Raspberry Pi's pins and I2C sensors, "
                                     "with the Python program for each."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(u"page"_s, u"The page to open: pins or sensors."_s, u"[page]"_s);
    parser.process(app);
    const QString page = parser.positionalArguments().value(0);
    if (!page.isEmpty() && page != u"pins"_s && page != u"sensors"_s) {
        std::fprintf(stderr, "mfruit-gpio: there is no page \"%s\": it is pins or sensors\n", qPrintable(page));
        return 2;
    }

    OneWindow one(u"org.mfruitos.Gpio"_s, lcGpio());
    switch (one.claim(page)) {
    case OneWindow::First:
        break;
    case OneWindow::PassedOn:
        return 0;
    case OneWindow::NoAnswer:
        std::fprintf(stderr, "mfruit-gpio: GPIO & Sensors is open already, and does not answer\n");
        return 1;
    }

    Bench bench(new Helper);
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"bench"_s, QVariant::fromValue(&bench)}, {u"startPage"_s, page}});
    engine.loadFromModule("MFruit.Gpio", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    one.setWindow(window);
    QObject::connect(&one, &OneWindow::pageRequested, window,
                     [window](const QString &page) { QMetaObject::invokeMethod(window, "openPage", page); });
    window->show();
    return QGuiApplication::exec();
}
