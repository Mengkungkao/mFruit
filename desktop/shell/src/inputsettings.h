// The mouse, the trackpad and the keyboard as the person chose them on
// Settings' Keyboard & Mouse page (InputChoices): the shell writes what labwc
// needs of it into the person's own labwc files, as Appearance does, and has
// labwc read them again:
//
//   rc.xml       <libinput>'s devices "non-touch" (mice) and "touchpad",
//                <mouse><doubleClickTime>, <keyboard>'s repeat
//   environment  XKB_DEFAULT_LAYOUT, _VARIANT and _OPTIONS
//
// Each part is written once something of it was chosen; until then a line of
// the person's own stays, and so does mfruitos-session's. A device is always
// written whole: labwc takes the last one of a category and nothing of those
// before it.
//
// A layout without the letters a to z gets "English (US)" beside it, with
// Super and Space to switch: otherwise no command and hardly any password
// could be typed.
#pragma once

#include "inputchoices.h"

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class InputSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    // Several changes in a row, as Restore Defaults makes, are one.
    static constexpr int settleMs = 60;

    explicit InputSettings(QObject *parent = nullptr);

private:
    // What is written together.
    struct Parts {
        QStringList mouse;
        QStringList touchpad;
        QStringList repeat;
        QString doubleClick;
        QStringList layouts;
        QStringList options;
    };

    Parts read() const;
    void apply();
    bool writeConfig(const Parts &next);
    bool writeEnvironment(const Parts &next);

    InputChoices m_choices;
    QTimer m_settle;
    // As it was last written, or found at the start.
    Parts m_last;
    bool m_started = false;
    // The system's own options (/etc/default/keyboard), which the session
    // gives every program.
    QStringList m_systemOptions;
};
