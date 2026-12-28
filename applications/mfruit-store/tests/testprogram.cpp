// For the tests: linked into mfruit-store's own main(), it makes the program
// read the tests' catalogue and dpkg file (MFRUIT_TEST_FOLDER), and do what a
// test writes to its standard input, a line at a time:
//
//     close                 closes the window, as its close button does
//     press <objectName>    presses a button in the window
//     look                  prints "window: <shown or hidden> <title>"
#include "packagekit.h"
#include "testcatalogue.h"
#include "testpictures.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTimer>

#include <cstdio>
#include <string>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

// By what is in what on the screen: a Repeater's items are not children of
// anything there.
QQuickItem *itemNamed(QQuickItem *item, const QString &name)
{
    if (item == nullptr || item->objectName() == name)
        return item;
    const auto children = item->childItems();
    for (QQuickItem *child : children) {
        if (QQuickItem *found = itemNamed(child, name))
            return found;
    }
    return nullptr;
}

void obey(const QString &line)
{
    const QWindowList windows = QGuiApplication::topLevelWindows();
    if (windows.isEmpty()) {
        std::printf("window: none\n");
    } else if (line == u"close"_s) {
        windows.first()->close();
    } else if (line.startsWith(u"press "_s)) {
        auto *window = qobject_cast<QQuickWindow *>(windows.first());
        QQuickItem *button = window != nullptr ? itemNamed(window->contentItem(), line.sliced(6)) : nullptr;
        std::printf("%s\n", button != nullptr && QMetaObject::invokeMethod(button, "click") ? "pressed" : "no button");
    } else if (line == u"look"_s) {
        std::printf("window: %s %s\n", windows.first()->isVisible() ? "shown" : "hidden",
                    qPrintable(windows.first()->title()));
    }
    std::fflush(stdout);
}

void read()
{
    static std::string pending;
    char bytes[256];
    const ssize_t size = ::read(STDIN_FILENO, bytes, sizeof bytes);
    if (size > 0)
        pending.append(bytes, size_t(size));
    for (auto end = pending.find('\n'); end != std::string::npos; end = pending.find('\n')) {
        const QString line = QString::fromStdString(pending.substr(0, end));
        pending.erase(0, end + 1);
        obey(line);
    }
}

void setUp()
{
    TestCatalogue::use(qEnvironmentVariable("MFRUIT_TEST_FOLDER"));
    TestPictures::takeAway();
    PackageKitTransaction::retryMs = 50;
    PackageKitTransaction::queuedMs = 80;
    QTimer::singleShot(0, qApp, [] {
        auto *input = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, qApp);
        QObject::connect(input, &QSocketNotifier::activated, qApp, [] { read(); });
    });
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(setUp)
