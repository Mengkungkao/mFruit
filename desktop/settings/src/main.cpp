// mfruit-settings: the mFruit OS Settings app. A C++ program; its views are
// QML, in the module MFruit.Settings that the build links into it, drawn
// with the MFruit design tokens and components (the mfruitos-theme package).
//
//     mfruit-settings                    the list of pages
//     mfruit-settings raspberry-pi       a page
//     mfruit-settings raspberry-pi/i2c   a setting on a page
//     mfruit-settings --list             every page and setting, one a line
//
// There is one Settings window: started again, it comes forward, at the page
// that was asked for (OneWindow in desktop/common).
#include "catalog.h"
#include "iconprovider.h"
#include "keyboardwatch.h"
#include "logging.h"
#include "onewindow.h"
#include "settingswindow.h"
#include "typingrule.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QWindow>
#include <cstdio>
#include <string_view>

Q_IMPORT_QML_PLUGIN(MFruit_SettingsPlugin)

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // --list, --version and --help print and exit: they need no screen, and
    // work over SSH.
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--list" || arg == "--version" || arg == "-v" || arg == "--help" || arg == "-h"
            || arg == "--help-all")
            qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    TypingRule::install();
    QGuiApplication::setApplicationName(u"mfruit-settings"_s);
    QGuiApplication::setApplicationDisplayName(u"Settings"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(MFRUITOS_SETTINGS_VERSION));
    QGuiApplication::setOrganizationName(u"mfruitos"_s);
    // The window's Wayland app ID, which the dock matches to the desktop file.
    QGuiApplication::setDesktopFileName(u"org.mfruitos.Settings"_s);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"mFruit OS Settings."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption list(u"list"_s, u"Print every page and setting that can be opened, and exit."_s);
    parser.addOption(list);
    parser.addPositionalArgument(u"page"_s, u"The page to open, as raspberry-pi, or a setting on it, as "
                                            "raspberry-pi/i2c (see --list)."_s,
                                 u"[page[/setting]]"_s);
    parser.process(app);

    Catalog catalog;
    if (!catalog.error().isEmpty())
        return 1;
    if (parser.isSet(list)) {
        for (const CatalogPage &page : catalog.pages()) {
            std::printf("%s\t%s\n", qPrintable(page.id), qPrintable(page.title));
            for (const CatalogItem &item : page.items)
                std::printf("%s/%s\t%s\n", qPrintable(page.id), qPrintable(item.id), qPrintable(item.title));
        }
        return 0;
    }
    const QStringList arguments = parser.positionalArguments();
    if (arguments.size() > 1) {
        std::fprintf(stderr, "mfruit-settings: open one page at a time\n");
        return 2;
    }
    const QString start = arguments.value(0);
    if (!start.isEmpty()) {
        const QString page = start.section(u'/', 0, 0);
        const QString item = start.section(u'/', 1);
        if (!catalog.hasPage(page) || (!item.isEmpty() && !catalog.hasItem(page, item))) {
            std::fprintf(stderr, "mfruit-settings: there is no page or setting called \"%s\": see mfruit-settings "
                                 "--list\n",
                         qPrintable(start));
            return 2;
        }
    }

    OneWindow one(u"org.mfruitos.Settings"_s, lcSettings());
    switch (one.claim(start)) {
    case OneWindow::First:
        break;
    case OneWindow::PassedOn:
        return 0;
    case OneWindow::NoAnswer:
        std::fprintf(stderr, "mfruit-settings: Settings is open already, and does not answer\n");
        return 1;
    }

    QQmlApplicationEngine engine;
    engine.addImageProvider(u"mfruiticon"_s, new IconProvider);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{u"startPath"_s, start}});
    engine.loadFromModule("MFruit.Settings", "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    one.setWindow(window);
    QObject::connect(&one, &OneWindow::pageRequested, window,
                     [window](const QString &page) { QMetaObject::invokeMethod(window, "openPage", page); });
    SettingsWindow size(window);
    size.open();
    const KeyboardWatch keyboard;
    QObject::connect(&keyboard, &KeyboardWatch::shownChanged, &size, &SettingsWindow::setKeyboardShown);
    return QGuiApplication::exec();
}
