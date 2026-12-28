// For the tests: linked into mfruit-gpio's own main(), it makes the program
// use the helper of this source tree (MFRUIT_TEST_HELPER, with the Python
// MFRUIT_TEST_PYTHON), and do what a test writes to its standard input, a line
// at a time:
//
//     close           closes the window, as its close button does
//     output <gpio>   switches a pin on
//     look            prints "<page> <state> <the pins it has> <helper's PID>"
#include "bench.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QSocketNotifier>
#include <QTimer>
#include <QWindow>

#include <cstdio>
#include <string>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

void obey(const QString &line)
{
    const QWindowList windows = QGuiApplication::topLevelWindows();
    if (windows.isEmpty())
        return;
    auto *bench = windows.first()->property("bench").value<Bench *>();
    if (line == u"close"_s) {
        windows.first()->close();
    } else if (line.startsWith(u"output "_s)) {
        bench->output(line.sliced(7).toInt(), true);
    } else if (line == u"look"_s) {
        QObject *view = windows.first()->findChild<QObject *>(u"gpioView"_s);
        QStringList mine;
        for (const int gpio : bench->pins()->mine())
            mine << QString::number(gpio);
        std::printf("%s %d [%s] %lld\n", qPrintable(view->property("page").toString()), int(bench->state()),
                    qPrintable(mine.join(u',')), bench->findChild<Helper *>()->processId());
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
    Helper::command = {qEnvironmentVariable("MFRUIT_TEST_PYTHON", u"/usr/bin/python3"_s), u"-I"_s,
                       qEnvironmentVariable("MFRUIT_TEST_HELPER")};
    QTimer::singleShot(0, qApp, [] {
        auto *input = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, qApp);
        QObject::connect(input, &QSocketNotifier::activated, qApp, [] { read(); });
    });
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(setUp)
