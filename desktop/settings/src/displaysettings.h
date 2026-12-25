// The screens, from the compositor through wlr-output-management: what each
// can show, how it is set, and changing it. labwc speaks it.
//
// A change that may leave the screen unreadable is asked about: it goes back
// by itself unless keep() is called in time. What is kept is written to
// ~/.config/mfruitos/displays.conf, which kanshi puts back at login
// (mfruitos-displays.service, in mfruitos-session).
//
// The Wayland connection is one of its own, not Qt's: it works whatever Qt
// draws on, and the tests can put a compositor of their own in its place.
// Events come when something changes: nothing is polled.
#pragma once

#include "displaylogic.h"

#include <QAbstractListModel>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <memory>

// The screens that are on, by their plugs.
class Screens : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    // The settings in words, as DisplayLogic::text; choices is how many
    // there are of each, in the order of DisplayLogic::Setting.
    enum Role { NameRole = Qt::UserRole + 1, TitleRole, ResolutionRole, RefreshRole, ScaleRole, RotationRole,
                ChoicesRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Changes the rows to these, row by row, so the list keeps what has not
    // changed and the keyboard focus on it.
    void update(const QList<DisplayLogic::Screen> &rows);

Q_SIGNALS:
    void countChanged();

private:
    QList<DisplayLogic::Screen> m_rows;
};

class DisplaySettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The compositor lets the screens be changed.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(Screens *screens READ screens CONSTANT)
    // For the list of pages: the resolution, or how many screens there are.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // A change waits for keep(), and goes back in this many seconds.
    Q_PROPERTY(bool asking READ asking NOTIFY askingChanged)
    // What was changed: "resolution", "refresh" or "rotation".
    Q_PROPERTY(QString askingAbout READ askingAbout NOTIFY askingChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)
    // How long it waits; the tests wait less.
    Q_PROPERTY(int secondsToAnswer MEMBER m_secondsToAnswer NOTIFY secondsToAnswerChanged)

public:
    explicit DisplaySettings(QObject *parent = nullptr);
    // A change that has not been answered goes back.
    ~DisplaySettings() override;

    bool available() const { return m_available; }
    Screens *screens() const { return m_model; }
    QString summary() const;
    bool asking() const { return m_asking; }
    QString askingAbout() const { return m_askingAbout; }
    int secondsLeft() const { return m_secondsLeft; }

    // Of a screen, by its plug: setting is "resolution", "refresh", "scale"
    // or "rotation". Each has value, text, detail and current.
    Q_INVOKABLE QVariantList choices(const QString &screen, const QString &setting) const;
    Q_INVOKABLE void choose(const QString &screen, const QString &setting, const QString &value);
    Q_INVOKABLE void keep();
    Q_INVOKABLE void goBack();

    // ~/.config/mfruitos/displays.conf.
    static QString path();

Q_SIGNALS:
    void changed();
    void askingChanged();
    void secondsLeftChanged();
    void secondsToAnswerChanged();
    // Something asked for did not happen; message says so to the person.
    void failed(const QString &message);

private:
    friend struct DisplayWire;
    friend struct ManagerListener;
    enum class Purpose { None, Change, GoBack };

    // From the wire: everything has been said, or the wire is gone.
    void read();
    void lost();
    void answered(bool applied);

    void apply(const QList<DisplayLogic::Screen> &screens, Purpose purpose);
    void ask();
    void stopAsking();
    void tick();
    void save(const QList<DisplayLogic::Screen> &screens);

    std::unique_ptr<struct DisplayWire> m_wire;
    Screens *m_model;
    bool m_available = false;
    // As the compositor says they are, by their plugs.
    QList<DisplayLogic::Screen> m_screens;
    // Being applied, why, and what there was before.
    Purpose m_applying = Purpose::None;
    QList<DisplayLogic::Screen> m_wanted;
    QList<DisplayLogic::Screen> m_before;
    // The screen being changed.
    QString m_changing;
    bool m_needsAnswer = false;

    bool m_asking = false;
    QString m_askingAbout;
    int m_secondsLeft = 0;
    int m_secondsToAnswer = 20;
    QTimer m_timer;
};
