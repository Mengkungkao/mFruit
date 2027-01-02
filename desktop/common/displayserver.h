// The screens, from the compositor through wlr-output-management: what each
// can show, how it is set, and changing it. labwc speaks it. Settings'
// DisplaySettings and the shell's Displays are this, each under its own name.
//
// A change that may leave the screen unreadable is asked about: it goes back
// by itself unless keep() is called in time. What is kept is written to
// ~/.config/mfruitos/displays.conf, which kanshi puts back at login
// (mfruitos-displays.service, in mfruitos-session).
//
// With several screens connected they can be extended, show the same, or only
// one of them is used; and one is the main screen, where the shell opens its
// panels. ~/.config/mfruitos/main-screen names that one: every program that
// has a DisplayServer sees it change.
//
// The Wayland connection is one of its own, not Qt's: it works whatever Qt
// draws on, and the tests can put a compositor of their own in its place.
// Events come when something changes: nothing is polled.
#pragma once

#include "displaylogic.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QLoggingCategory>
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

class DisplayServer : public QObject
{
    Q_OBJECT
    // The compositor lets the screens be changed.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(Screens *screens READ screens CONSTANT)
    // For the list of pages: the resolution, or how many screens there are.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // A change waits for keep(), and goes back in this many seconds.
    Q_PROPERTY(bool asking READ asking NOTIFY askingChanged)
    // What was changed: "resolution", "refresh", "rotation" or "arrangement".
    Q_PROPERTY(QString askingAbout READ askingAbout NOTIFY askingChanged)
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY secondsLeftChanged)
    // How long it waits; the tests wait less.
    Q_PROPERTY(int secondsToAnswer MEMBER m_secondsToAnswer NOTIFY secondsToAnswerChanged)
    // With several screens connected, how they can work together: each has
    // value, text, detail (why it is not possible), current and possible.
    // Empty with one.
    Q_PROPERTY(QVariantList arrangements READ arrangements NOTIFY changed)
    // The value of the one in use, or "".
    Q_PROPERTY(QString arrangement READ arrangement NOTIFY changed)
    // Where the screens that are on stand: each has name, title, x, y, width,
    // height and main.
    Q_PROPERTY(QVariantList layout READ layout NOTIFY changed)
    // Every connected screen as it is, or would be, on the extended desktop, in
    // the order of arrangements: x, y, width, height and builtIn. For their
    // pictures. Empty with a single screen.
    Q_PROPERTY(QVariantList shapes READ shapes NOTIFY changed)
    // The plug of the main screen, or "" when none is on.
    Q_PROPERTY(QString mainScreen READ mainScreen NOTIFY changed)
    // Looks after the screens as they come and go, where kanshi and the
    // compositor leave off: turns the others on when the only one in use is
    // unplugged, and puts one back that was moved aside for a new one. For
    // one program in the session: the shell.
    Q_PROPERTY(bool caretaker READ caretaker WRITE setCaretaker NOTIFY caretakerChanged)
    // How long kanshi has to turn one on first, in ms.
    Q_PROPERTY(int patience MEMBER m_patience NOTIFY caretakerChanged)

public:
    explicit DisplayServer(const QLoggingCategory &log, QObject *parent = nullptr);
    // A change that has not been answered goes back.
    ~DisplayServer() override;

    bool available() const { return m_available; }
    Screens *screens() const { return m_model; }
    QString summary() const;
    bool asking() const { return m_asking; }
    QString askingAbout() const { return m_askingAbout; }
    int secondsLeft() const { return m_secondsLeft; }
    bool caretaker() const { return m_caretaker; }
    void setCaretaker(bool caretaker);
    QVariantList arrangements() const;
    QString arrangement() const { return DisplayLogic::together(m_screens); }
    QVariantList layout() const;
    QVariantList shapes() const;
    QString mainScreen() const { return DisplayLogic::mainScreen(m_screens, m_main); }

    // Waits until the compositor has said what screens there are, but no
    // longer than this, in ms. Without it available says when it has.
    bool waitForScreens(int patience);

    // Of a screen, by its plug: setting is "resolution", "refresh", "scale"
    // or "rotation". Each has value, text, detail and current.
    Q_INVOKABLE QVariantList choices(const QString &screen, const QString &setting) const;
    Q_INVOKABLE void choose(const QString &screen, const QString &setting, const QString &value);
    // One of arrangements, by its value. It is asked about.
    Q_INVOKABLE void arrange(const QString &arrangement);
    // A screen is let go of at a place in the desktop, or put on a side of
    // the other: "left", "right", "above" or "below".
    Q_INVOKABLE void place(const QString &screen, int x, int y);
    Q_INVOKABLE void placeBeside(const QString &screen, const QString &side);
    Q_INVOKABLE void setMainScreen(const QString &screen);
    Q_INVOKABLE void keep();
    Q_INVOKABLE void goBack();

    // ~/.config/mfruitos/displays.conf, and main-screen beside it.
    static QString path();
    static QString mainPath();

Q_SIGNALS:
    void changed();
    void askingChanged();
    void secondsLeftChanged();
    void secondsToAnswerChanged();
    void caretakerChanged();
    // Something asked for did not happen; message says so to the person.
    void failed(const QString &message);

private:
    friend struct DisplayWire;
    friend struct ManagerListener;
    enum class Purpose { None, Change, GoBack, TurnOn, PutBack };

    // From the wire: everything has been said, or the wire is gone.
    void read();
    void lost();
    void answered(bool applied);

    // Whether a change can be made now.
    bool ready() const;
    void change(const QList<DisplayLogic::Screen> &screens, const QString &screen, const QString &about, bool ask);
    void apply(const QList<DisplayLogic::Screen> &screens, Purpose purpose);
    void turnOneOn();
    void putBack();
    void readMain();
    void ask();
    void stopAsking();
    void tick();
    void tellSystem(const QList<DisplayLogic::Screen> &screens);
    void save(const QList<DisplayLogic::Screen> &screens);
    QString savedText() const;

    const QLoggingCategory &m_log;
    std::unique_ptr<struct DisplayWire> m_wire;
    Screens *m_model;
    bool m_available = false;
    // As the compositor says they are, by their plugs.
    QList<DisplayLogic::Screen> m_screens;
    // Being applied, why, and what there was before.
    Purpose m_applying = Purpose::None;
    QList<DisplayLogic::Screen> m_wanted;
    QList<DisplayLogic::Screen> m_before;
    // The screen being changed; "" for all of them.
    QString m_changing;
    bool m_needsAnswer = false;

    bool m_asking = false;
    QString m_askingAbout;
    int m_secondsLeft = 0;
    int m_secondsToAnswer = 20;
    QTimer m_timer;

    // What main-screen says.
    QString m_main;
    QFileSystemWatcher m_folder;
    bool m_caretaker = false;
    int m_patience = 2000;
    QTimer m_noneOn;
    // Those that were on when any last was.
    QList<DisplayLogic::Screen> m_lastOn;
    // Others have come, and it is not clear yet that they stand where they
    // were kept.
    bool m_othersCame = false;
    QTimer m_settled;
};
