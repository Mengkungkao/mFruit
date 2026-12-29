// App icons for QML, from the icon theme: image://mfruiticon/<name>, where
// name is a .desktop file's Icon (a theme icon name or an absolute path).
// Each comes as a square tile of the size asked for (icontile.h): full
// bleed, or a figure on a light plate; with ?shape=light or ?shape=dark after
// the name, as AppIcon's shaped asks for it, a squircle.
// The theme is mFruit (mfruitos-desktop-theme), which falls back to Adwaita
// and hicolor, where apps put their icons.
#pragma once

#include <QIcon>
#include <QQuickImageProvider>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class IconProvider : public QQuickImageProvider
{
public:
    IconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;

    // The icon for a name or path: null if there is none.
    static QIcon icon(const QString &id);
    static bool has(const QString &id) { return !icon(id).isNull(); }
    // image://mfruiticon/<id>.
    static QUrl url(const QString &id);
    // Names the icon theme, once.
    static void setUp();
};

// Whether an app has an icon, so that QML asks the provider only for the
// ones that exist and draws the others itself, with no warning.
class Icons : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Icons(QObject *parent = nullptr);
    Q_INVOKABLE bool has(const QString &id) const;
    // image://mfruiticon/<id>, or an empty URL for an app without one.
    Q_INVOKABLE QUrl url(const QString &id) const;
};
