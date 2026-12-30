#include "programs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

QString Programs::folder;

QString Programs::save(const QString &name, const QString &text, QString &error)
{
    const QString own = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + u"/GPIO Programs"_s;
    return save(folder.isEmpty() ? own : folder, name, text, error);
}

QString Programs::save(const QString &folder, const QString &name, const QString &text, QString &error)
{
    if (!QDir().mkpath(folder)) {
        error = u"the folder %1 cannot be made"_s.arg(folder);
        return {};
    }
    const QByteArray bytes = text.toUtf8();
    const QFileInfo parts(name);
    for (int number = 1; number < 1000; ++number) {
        const QString path = number == 1 ? folder + u'/' + name
                                         : u"%1/%2_%3.%4"_s.arg(folder, parts.completeBaseName())
                                               .arg(number).arg(parts.suffix());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            if (file.write(bytes) == bytes.size() && file.flush())
                return path;
            error = file.errorString();
            file.remove();
            return {};
        }
        if (!QFileInfo::exists(path)) {
            error = file.errorString();
            return {};
        }
        if (file.open(QIODevice::ReadOnly) && file.readAll() == bytes)
            return path;
    }
    error = u"there are too many of them"_s;
    return {};
}
