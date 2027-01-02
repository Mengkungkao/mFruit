// mfruit-lock: the lock screen of the mFruit OS desktop. It locks the session
// (SessionLock), asks for the person's password on every screen, and ends when
// it is right. mfruitos-lock.service starts it, and starts it again when it
// ends in any other way: the screens stay locked meanwhile.
//
// Exit status: 0 when the desktop is unlocked, or was not to be locked: the
// person has no password, or another program has the lock. 2 when the
// compositor cannot lock. 1 for anything else, after which it is tried again.
#include "account.h"
#include "desktoplook.h"
#include "logging.h"
#include "pam.h"
#include "passcode.h"
#include "personpicture.h"
#include "sessionlock.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlExtensionPlugin>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include <chrono>
#include <string_view>

#include <sys/prctl.h>

Q_IMPORT_QML_PLUGIN(MFruit_LockPlugin)

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

// How long the lock screen takes to leave, once the password is right
// (LockScreen's leave, Theme.motion.fade).
constexpr auto leaving = 210ms;

// Whoever pressed Super+L should know why nothing happened.
void sayThereIsNoPassword()
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s,
                                                       u"/org/freedesktop/Notifications"_s,
                                                       u"org.freedesktop.Notifications"_s, u"Notify"_s);
    call << u"Lock Screen"_s << 0u << u"system-lock-screen"_s << u"The screen can\u2019t be locked"_s
         << u"You have no password to unlock it with."_s << QStringList() << QVariantMap() << -1;
    QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
}

} // namespace

int main(int argc, char *argv[])
{
    // What is typed must not end up in a file when it crashes, nor be read by
    // another program of the person's.
    prctl(PR_SET_DUMPABLE, 0);
    // --version and --help print and exit: they need no screen.
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--version" || arg == "-v" || arg == "--help" || arg == "-h" || arg == "--help-all")
            qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"mfruit-lock"_s);
    QGuiApplication::setApplicationVersion(QStringLiteral(MFRUITOS_LOCK_VERSION));
    QGuiApplication::setOrganizationName(u"mfruitos"_s);
    // A screen may go, with its window, while the session is locked.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Locks the desktop until the person's password is typed."_s);
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    const Account account = Account::me();
    switch (account.password()) {
    case Account::Usable:
        break;
    case Account::None:
        qCWarning(lcLock) << "lock: there is no password to unlock with, so the desktop stays open";
        sayThereIsNoPassword();
        return 0;
    case Account::Unknown:
        return 1;
    }

    PasswordCheck check([user = account.name.toLocal8Bit()](const Secret &secret) {
        // The screen sees the wait for itself (TryWait).
        if (passwordWaits(secret))
            return PasswordCheck::Wrong;
        const PasswordCheck::Answer answer = askPam("mfruitos-lock", user.constData(), secret);
        if (answer == PasswordCheck::Right)
            renewPasscode(secret);
        return answer;
    });
    check.setPasscode(askPasscode, passcodeUsable);

    // How it looks, once for all the windows; before the lock, so that a fault
    // in it leaves the desktop open.
    QQmlApplicationEngine engine;
    const DesktopLook desktop;
    const QUrl wallpaper = desktop.wallpaper(desktop.dark());
    engine.setInitialProperties({{u"accent"_s, desktop.accent()}});
    engine.loadFromModule("MFruit.Lock", "Look");
    QQmlComponent component(&engine, "MFruit.Lock", "LockWindow");
    if (engine.rootObjects().isEmpty() || !component.isReady()) {
        qCWarning(lcLock).noquote() << "lock: no lock screen -" << component.errorString();
        return 1;
    }

    SessionLock lock([&](QScreen *) -> QWindow * {
        QObject *made = component.createWithInitialProperties({{u"check"_s, QVariant::fromValue(&check)},
                                                               {u"realName"_s, account.realName},
                                                               {u"initials"_s, account.initials},
                                                               {u"picture"_s, PersonPicture::of(account.name)},
                                                               {u"wallpaper"_s, wallpaper}});
        auto *window = qobject_cast<QQuickWindow *>(made);
        if (!window) {
            qCWarning(lcLock).noquote() << "lock: no window -" << component.errorString();
            delete made;
        }
        return window;
    });
    QObject::connect(&check, &PasswordCheck::accepted, &lock, [&lock] {
        // By the clock, not when something has been drawn: a screen that is
        // off draws nothing, and the desktop opens all the same.
        QTimer::singleShot(leaving, &lock, [&lock] {
            // Started again when it did not work: ending well would leave the
            // screens locked with nothing on them.
            QCoreApplication::exit(lock.unlock() ? 0 : 1);
        });
    });
    QObject::connect(&lock, &SessionLock::finished, &app, [] { QCoreApplication::exit(0); });
    if (!lock.lock()) {
        qCWarning(lcLock) << "lock: the compositor cannot lock the session";
        return 2;
    }
    return QGuiApplication::exec();
}
