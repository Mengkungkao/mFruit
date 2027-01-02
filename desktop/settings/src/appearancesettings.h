// How the desktop looks: light or dark, the accent colour and the wallpaper,
// in GNOME's settings (DesktopLook). Settings writes what the person chooses
// there and the shell applies it; what others change there shows here.
//
// The wallpapers are the gradient that follows the accent ("accent"), the
// drawings installed as backgrounds/mfruitos/NAME-light.* and NAME-dark.* in
// the data folders, and the person's own picture, once there is one, of
// which Settings keeps a copy (OwnPicture).
#pragma once

#include "desktoplook.h"
#include "ownpicture.h"

#include <QAbstractListModel>
#include <QObject>
#include <QThreadPool>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

struct WallpaperChoice {
    QString id;
    QString name;
    // Both empty for the gradient, and the same file twice for a photo.
    QUrl light;
    QUrl dark;
    bool current = false;

    bool operator==(const WallpaperChoice &) const = default;
};

class Wallpapers : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, LightRole, DarkRole, CurrentRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const QList<WallpaperChoice> &choices() const { return m_choices; }
    // Changes the rows to these, so that the list keeps what has not changed
    // and the keyboard focus on it.
    void update(const QList<WallpaperChoice> &choices);

Q_SIGNALS:
    void countChanged();

private:
    QList<WallpaperChoice> m_choices;
};

class AppearanceSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed.
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    // By GNOME's name, one of Theme.accents; empty before GNOME 47.
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(Wallpapers *wallpapers READ wallpapers CONSTANT)
    // The wallpaper in use: a file, or empty for the gradient.
    Q_PROPERTY(QUrl lightWallpaper READ lightWallpaper NOTIFY changed)
    Q_PROPERTY(QUrl darkWallpaper READ darkWallpaper NOTIFY changed)
    // For the list of pages: "Light" or "Dark".
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // A picture is being copied.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // For the picture chooser: what a picture is called, and where to start.
    Q_PROPERTY(QStringList nameFilters READ nameFilters CONSTANT)
    Q_PROPERTY(QUrl startFolder READ startFolder CONSTANT)

public:
    explicit AppearanceSettings(QObject *parent = nullptr);
    ~AppearanceSettings() override;

    bool available() const { return m_look.available(); }
    bool dark() const { return m_look.dark(); }
    QString accent() const { return m_look.accent(); }
    Wallpapers *wallpapers() const { return m_wallpapers; }
    QUrl lightWallpaper() const { return m_look.wallpaper(false); }
    QUrl darkWallpaper() const { return m_look.wallpaper(true); }
    QString summary() const;
    bool busy() const { return m_busy; }
    QStringList nameFilters() const;
    QUrl startFolder() const;

    Q_INVOKABLE void setDark(bool dark);
    Q_INVOKABLE void setAccent(const QString &accent);
    Q_INVOKABLE void chooseWallpaper(const QString &id);
    // Copies the picture, away from the window's thread, and uses the copy.
    Q_INVOKABLE void choosePicture(const QUrl &picture);

    // Where the copies are.
    static QString ownFolder();

Q_SIGNALS:
    void changed();
    void busyChanged();
    // What to tell the person.
    void failed(const QString &message);

private:
    void refresh();
    void finishPicture();
    void tell(bool done);

    DesktopLook m_look;
    Wallpapers *m_wallpapers;
    // The picture being copied. The thread writes m_kept, and it is read
    // once the thread has said so, or is over.
    QThreadPool m_pool;
    OwnPicture::Kept m_kept;
    bool m_busy = false;
    // Something else was chosen meanwhile.
    bool m_dropped = false;
};
