// How the person wants the dock, the home screen and the windows, on
// Settings' Desktop & Dock page, in GSettings (kept by dconf):
//
//   org.gnome.desktop.wm.preferences  action-double-click-titlebar, which
//                                     apps with a title bar of their own read
//   org.mfruitos.desktop.dock         the rest (mFruit OS's own, from
//                                     mfruitos-shell)
//
// Settings writes them, and the shell follows: the dock and the home screen
// by themselves, the windows through labwc's file (WindowSettings). A change
// made by anyone is announced: nothing is polled.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class DeskChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // mFruit OS's settings are installed (mfruitos-shell).
    Q_PROPERTY(bool available READ available CONSTANT)
    // Times the size for the screen, from 0.5 to 2.
    Q_PROPERTY(double dockSize READ dockSize WRITE setDockSize NOTIFY changed)
    // How many times as large an icon is under the pointer, from 1 to 2.
    Q_PROPERTY(double magnification READ magnification WRITE setMagnification NOTIFY changed)
    // "behind", "visible" or "hidden".
    Q_PROPERTY(QString withWindows READ withWindows WRITE setWithWindows NOTIFY changed)
    Q_PROPERTY(bool runningApps READ runningApps WRITE setRunningApps NOTIFY changed)
    // "small", "medium" or "large", and that in times the medium one.
    Q_PROPERTY(QString homeIconSize READ homeIconSize WRITE setHomeIconSize NOTIFY changed)
    Q_PROPERTY(double homeIconScale READ homeIconScale NOTIFY changed)
    // GNOME's settings have it (gsettings-desktop-schemas).
    Q_PROPERTY(bool canDoubleClick READ canDoubleClick CONSTANT)
    // "full-screen", "minimise" or "nothing".
    Q_PROPERTY(QString doubleClick READ doubleClick WRITE setDoubleClick NOTIFY changed)
    Q_PROPERTY(bool edgeSplit READ edgeSplit WRITE setEdgeSplit NOTIFY changed)

public:
    explicit DeskChoices(QObject *parent = nullptr);
    ~DeskChoices() override;

    bool available() const { return m_own; }
    double dockSize() const;
    double magnification() const;
    QString withWindows() const;
    bool runningApps() const;
    QString homeIconSize() const;
    double homeIconScale() const;
    bool canDoubleClick() const { return m_windows; }
    QString doubleClick() const;
    bool edgeSplit() const;

    // Whether the person chose it, or it is as it came.
    bool doubleClickChosen() const;
    bool edgeSplitChosen() const;

    void setDockSize(double size);
    void setMagnification(double magnification);
    void setWithWindows(const QString &what);
    void setRunningApps(bool on);
    void setHomeIconSize(const QString &size);
    void setDoubleClick(const QString &what);
    void setEdgeSplit(bool on);

    // As they came; which apps are there is the shell's to put back.
    Q_INVOKABLE void restoreDock();
    Q_INVOKABLE void restoreHome();

Q_SIGNALS:
    void changed();

private:
    // GSettings, as opaque pointers: GLib's headers stay out of this one.
    void *m_own = nullptr;
    void *m_windows = nullptr;
};
