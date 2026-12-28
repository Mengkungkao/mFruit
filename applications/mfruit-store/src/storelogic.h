// What mFruit Store decides about a package without PackageKit. No D-Bus here.
#pragma once

#include <QString>
#include <QStringList>

namespace storelogic {

enum class Action { None, Install, Update, Remove };

// Whether a package is mFruit OS's own: what would take one away is not done.
bool isOurs(const QString &package);
bool anyIsOurs(const QStringList &packages);

// A version as people know it, "3.0.24" for "1:3.0.24-0+deb13u1+rpt4"; more
// of it when it would look the same as other, which it is not.
QString versionText(const QString &version, const QString &other = {});

// What to say when an action fails, of an app called name; code and details
// are PackageKit's.
QString problemText(Action action, const QString &name, uint code, const QString &details);

} // namespace storelogic
