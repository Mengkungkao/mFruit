// mfruit-store: mFruit Store. A C++ program; its views are QML, in the
// module MFruit.Store that the build links into it, drawn with the MFruit
// design tokens and components (the mfruitos-theme package).
//
//     mfruit-store                 the list of apps
//     mfruit-store vlc             an app, by its package, desktop file or ID
//     mfruit-store music player    what a search finds
//
// There is one mFruit Store window: started again, it comes forward, at the app
// that was asked for (OneWindow in desktop/common). Closed while something is
// being installed or removed, the program goes on without a window until that
// is done; started meanwhile, the window comes back.
#include "fileicons.h"
#include "iconprovider.h"
#include "logging.h"
#include "onewindow.h"
#include "pictures.h"
#include "store.h"
#include "typingrule.h"
#include "wheel.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QWindow>
#include <cstdio>
#include <string_view>

Q_IMPORT_QML_PLUGIN(MFruit_StorePlugin)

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
    QGuiApplication::setApplicationName(u"mfruit-store"_s);
    QGuiApplication::setApplicationDisplayName(u"mFruit Store"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(MFRUITOS_STORE_VERSION));
    QGuiApplication::setOrganizationName(u"mfruitos"_s);
    // The window's Wayland app ID, which the dock matches to the desktop file.
    QGuiApplication::setDesktopFileName(u"org.mfruitos.Store"_s);
    // endWhenDone, below, does it.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"mFruit Store: installs, updates and removes apps."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(u"app"_s, u"The app to open, by its package, such as vlc; or words to search for."_s,
                                 u"[app]"_s);
    parser.process(app);
    const QString start = parser.positionalArguments().join(u' ');

    OneWindow one(u"org.mfruitos.Store"_s, lcStore());
    switch (one.claim(start)) {
    case OneWindow::First:
        break;
    case OneWindow::PassedOn:
        return 0;
    case OneWindow::NoAnswer:
        std::fprintf(stderr, "mfruit-store: mFruit Store is open already, and does not answer\n");
        return 1;
    }

    wheel::setUp();
    Store store;
    // The engine asks it for as long as it lives.
    PictureNetwork network;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&network);
    engine.addImageProvider(u"mfruiticon"_s, new IconProvider);
    engine.addImageProvider(u"mfruitfile"_s, new FileIcons);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"store"_s, QVariant::fromValue(&store)}, {u"startWord"_s, start}});
    engine.loadFromModule("MFruit.Store", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    one.setWindow(window);
    QObject::connect(&one, &OneWindow::pageRequested, window,
                     [window](const QString &word) { QMetaObject::invokeMethod(window, "openWord", word); });
    // It fills the screen in mFruit OS (labwc's rule in desktop/session). The
    // rule comes after the window: asked for here, it opens at that size, not
    // small first, with a page that is laid out twice.
    window->showMaximized();

    const auto endWhenDone = [window, &store] {
        if (!window->isVisible() && !store.busy())
            QCoreApplication::quit();
    };
    QObject::connect(window, &QWindow::visibleChanged, &app, endWhenDone);
    QObject::connect(&store, &Store::busyChanged, &app, endWhenDone);
    return QGuiApplication::exec();
}
