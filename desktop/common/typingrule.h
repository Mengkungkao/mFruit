// Tells the compositor that text is typed only while a text field has the
// keyboard. Qt 6.8 says so for every window that gets the keyboard, and takes
// it back only when the window loses it: the on-screen keyboard came up for
// Control Centre, or an app that just started, and stayed when a text field
// was left.
//
//     TypingRule::install();   // once, after QGuiApplication
//
// It does nothing where the compositor has no zwp_text_input_v3. There is no
// public way to say it: this uses QtWaylandClient's private headers.
#pragma once

#include <QObject>

class TypingRule : public QObject
{
    Q_OBJECT

public:
    static void install();

    bool eventFilter(QObject *object, QEvent *event) override;

private:
    explicit TypingRule(QObject *parent);

    void focusChanged(QObject *object);
    bool isField(QObject *object);

    // Its own question is on its way.
    bool m_asking = false;
    // It took back what Qt said.
    bool m_takenBack = false;
};
