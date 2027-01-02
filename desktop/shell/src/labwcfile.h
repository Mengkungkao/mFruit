// The person's own labwc files, ~/.config/labwc/rc.xml and environment, which
// the session reads over mFruit OS's in /etc/xdg/labwc/. The shell sets a few
// values in them (Appearance); what else is there stays, comments too.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>
#include <optional>
#include <utility>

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

// The file with these values of <libinput>'s <device> for a category
// ("touchpad", "non-touch"): in the last one there is, which is the one that
// labwc takes, or a new one. What else is in the file stays to the letter.
// Nothing when it is not XML.
std::optional<QByteArray> withDevice(const QByteArray &rcxml, const QString &category,
                                     const QList<std::pair<QString, QString>> &values);

// The file with an element in a section: in place of the last one there that
// is ours, by its name and its text, or else at the section's end, which wins
// over what is before it. What else is in the file stays to the letter.
// Nothing when it is not XML.
std::optional<QByteArray> withChild(const QByteArray &rcxml, const QString &section,
                                    const std::function<bool(const QString &name, const QString &text)> &ours,
                                    const QString &element);

// NAME=value in the environment file; empty when it is not there.
QString variable(const QByteArray &environment, const QByteArray &name);
QByteArray withVariable(const QByteArray &environment, const QByteArray &name, const QByteArray &value);

// Null for no file, or an empty one; nothing when it cannot be read.
std::optional<QByteArray> read(const QString &path);
// Whole or not at all, and the folder made first. False when it cannot be.
bool write(const QString &path, const QByteArray &text);

} // namespace LabwcFile
