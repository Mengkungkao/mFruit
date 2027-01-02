// What the picture chooser shows (PictureChooser.qml): the places where a
// person keeps pictures, and one folder's folders and pictures.
//
//     PictureFolder { id: folder; nameFilters: ["Pictures (*.jpg *.png)"] }
//     ... folder.start(url), folder.places, folder.entries, folder.up
//
// It only reads the names, when it is asked to: the pictures themselves are
// for the view.
#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class PictureFolder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // As QtQuick.Dialogs has them: patterns in brackets.
    Q_PROPERTY(QStringList nameFilters READ nameFilters WRITE setNameFilters NOTIFY nameFiltersChanged)
    // Where pictures are: each { name, url }. Pictures, Downloads, Desktop
    // and the home folder, as far as they are there, then what is plugged in.
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)
    // Which of them the folder is in, or -1.
    Q_PROPERTY(int place READ place NOTIFY changed)
    Q_PROPERTY(QUrl folder READ folder WRITE setFolder NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    // The folder above, and its name; empty at a place.
    Q_PROPERTY(QUrl up READ up NOTIFY changed)
    Q_PROPERTY(QString upName READ upName NOTIFY changed)
    // Each { name, url, folder }: first the folders, by name, then the
    // pictures, the newest first.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    // Where the pictures begin in entries.
    Q_PROPERTY(int firstPicture READ firstPicture NOTIFY changed)

public:
    explicit PictureFolder(QObject *parent = nullptr);

    QStringList nameFilters() const { return m_nameFilters; }
    void setNameFilters(const QStringList &nameFilters);
    QVariantList places() const;
    int place() const;
    QUrl folder() const { return QUrl::fromLocalFile(m_folder); }
    void setFolder(const QUrl &folder);
    QString name() const;
    QUrl up() const;
    QString upName() const;
    QVariantList entries() const { return m_entries; }
    int firstPicture() const { return m_firstPicture; }

    // Opens at the folder if it has pictures, or else at the first place
    // that has some: an empty one is no help.
    Q_INVOKABLE void start(const QUrl &folder);
    // Reads the places and the folder again.
    Q_INVOKABLE void refresh();

    // Where drives are plugged in, for tests.
    static inline QStringList driveFolders;

Q_SIGNALS:
    void nameFiltersChanged();
    void changed();

private:
    struct Place {
        QString name;
        QString path;
    };
    void readPlaces();
    void readFolder();
    bool hasPictures(const QString &path) const;
    QString nameOf(const QString &path) const;
    QString above() const;

    QStringList m_nameFilters;
    QStringList m_patterns;
    QList<Place> m_places;
    QString m_folder;
    QVariantList m_entries;
    int m_firstPicture = 0;
};
