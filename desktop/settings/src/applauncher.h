// Opens another app, through mfruitos-core (org.mfruitos.Core1.Apps on the
// session bus), as the home screen does: the app does not end with Settings.
#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class QObject;

namespace AppLauncher {

// The app that opens files of a type, by its desktop file's name; "" when
// there is none.
QString appFor(const QString &type);
// Starts an app with files or addresses; failed hears why it did not start,
// unless context has gone.
void launch(QObject *context, const QString &app, const QStringList &uris,
            const std::function<void(const QString &)> &failed);

} // namespace AppLauncher
