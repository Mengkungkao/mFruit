// The icons that came with the archives' lists and with Pi-Apps, by the path of
// their file, as image://mfruitfile/<path>. Unlike IconProvider, which has the
// icon theme and so works on the main thread, this reads and draws them on
// another one: a list that scrolls does not wait for them. It gives them their
// shape as well, when asked for with ?shape=light or ?shape=dark.
#pragma once

#include <QQuickImageProvider>
#include <QUrl>

class FileIcons : public QQuickImageProvider
{
    Q_OBJECT

public:
    FileIcons();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    static QUrl url(const QString &path);
};
