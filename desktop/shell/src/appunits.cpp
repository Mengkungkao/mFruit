#include "appunits.h"

#include "apps.h"
#include "logging.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <signal.h>

using namespace Qt::StringLiterals;

static QDBusMessage manager(const QString &method)
{
    return QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                          u"org.freedesktop.systemd1.Manager"_s, method);
}

QStringList AppUnits::ofApp(const QStringList &units, const QString &desktopId)
{
    QString id = desktopId;
    if (id.endsWith(".desktop"_L1))
        id.chop(8);
    if (id.isEmpty())
        return {};
    // A '-' in an ID is escaped, so the parts are apart.
    const QString escaped = Apps::escapeUnitName(id);
    QStringList its;
    for (const QString &unit : units) {
        if (!unit.startsWith("app-"_L1))
            continue;
        QString stem = unit.mid(4);
        QString named;
        if (stem.endsWith(".scope"_L1)) {
            stem.chop(6);
            const QStringList parts = stem.split(u'-');
            if (parts.size() == 2 || parts.size() == 3)
                named = parts.at(parts.size() - 2);
        } else if (stem.endsWith(".service"_L1)) {
            stem.chop(8);
            const QStringList parts = stem.section(u'@', 0, 0).split(u'-');
            if (parts.size() <= 2)
                named = parts.last();
        }
        if (named == escaped)
            its << unit;
    }
    return its;
}

void AppUnits::list(const QString &desktopId, const std::function<void(const QStringList &, const QString &)> &then)
{
    auto call = manager(u"ListUnitsByPatterns"_s);
    call << QStringList{u"active"_s, u"activating"_s, u"deactivating"_s} << QStringList{u"app-*"_s};
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, desktopId, then] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            then({}, reply.errorMessage());
            return;
        }
        QStringList units;
        if (reply.signature() == "a(ssssssouso)"_L1) {
            const auto argument = reply.arguments().constFirst().value<QDBusArgument>();
            argument.beginArray();
            while (!argument.atEnd()) {
                QString name, text;
                QDBusObjectPath path;
                uint job = 0;
                argument.beginStructure();
                argument >> name >> text >> text >> text >> text >> text >> path >> job >> text >> path;
                argument.endStructure();
                units << name;
            }
            argument.endArray();
        }
        then(ofApp(units, desktopId), {});
    });
}

void AppUnits::find(const QString &desktopId)
{
    list(desktopId, [this, desktopId](const QStringList &units, const QString &) {
        Q_EMIT found(desktopId, !units.isEmpty());
    });
}

void AppUnits::end(const QString &desktopId)
{
    // As they are now: it may have started again since.
    list(desktopId, [this, desktopId](const QStringList &units, const QString &error) {
        if (!error.isEmpty()) {
            Q_EMIT failed(desktopId, error);
            return;
        }
        for (const QString &unit : units) {
            auto call = manager(u"KillUnit"_s);
            call << unit << u"all"_s << int(SIGKILL);
            qCInfo(lcDock).noquote() << "dock: ending" << unit;
            auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
            connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, desktopId, unit] {
                watcher->deleteLater();
                const QDBusPendingReply<> reply = *watcher;
                // It ended by itself meanwhile.
                if (!reply.isError() || reply.error().name() == "org.freedesktop.systemd1.NoSuchUnit"_L1)
                    return;
                qCWarning(lcDock).noquote() << "dock: cannot end" << unit + u':' << reply.error().message();
                Q_EMIT failed(desktopId, reply.error().message());
            });
        }
    });
}
