// The person's own labwc files, ~/.config/labwc/rc.xml and environment, which
// the session reads over mFruit OS's in /etc/xdg/labwc/. The shell sets a few
// values in them (Appearance); what else is there stays, comments too.
#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace LabwcFile {

// In $XDG_CONFIG_HOME, or ~/.config: "rc.xml", "environment".
QString path(const QString &name);

// <section><key> in rc.xml, or the section's attribute of that name; empty
// when it is not there, nothing (nullopt) when the file is not XML.
std::optional<QString> value(const QByteArray &rcxml, const QString &section, const QString &key);
// The file with that value set: a new one when there is none (null). The very
// same bytes when it is so already; nothing when it is not XML.
std::optional<QByteArray> withValue(const QByteArray &rcxml, const QString &section, const QString &key,
                                    const QString &value);

// NAME=value in the environment file; empty when it is not there.
QString variable(const QByteArray &environment, const QByteArray &name);
QByteArray withVariable(const QByteArray &environment, const QByteArray &name, const QByteArray &value);

// Null for no file, or an empty one; nothing when it cannot be read.
std::optional<QByteArray> read(const QString &path);
// Whole or not at all, and the folder made first. False when it cannot be.
bool write(const QString &path, const QByteArray &text);

} // namespace LabwcFile
