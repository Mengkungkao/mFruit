#include "personpicture.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>

using namespace Qt::StringLiterals;

QString PersonPicture::folder()
{
    return qEnvironmentVariable("MFRUIT_PERSON_PICTURES", u"/var/lib/AccountsService/icons"_s);
}

QUrl PersonPicture::of(const QString &name)
{
    if (name.isEmpty() || name.contains(u'/'))
        return {};
    QFile file(folder() + u'/' + name);
    if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly) || file.read(8) != "\x89PNG\r\n\x1a\n"_ba)
        return {};
    QUrl url = QUrl::fromLocalFile(file.fileName());
    url.setFragment(QString::number(QFileInfo(file).lastModified().toMSecsSinceEpoch()));
    return url;
}
