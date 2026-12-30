// One of the figures at the top of the window: its value in words, and what it
// was in the last two minutes, for the line.
#pragma once

#include <QList>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <functional>

class Meter : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Activity has them")
    // This computer has it.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
    // The oldest first; at most length of them, a look apart.
    Q_PROPERTY(QList<double> history READ history NOTIFY changed)
    Q_PROPERTY(int length READ length CONSTANT)
    // Where the line's bottom and top are.
    Q_PROPERTY(double bottom READ bottom NOTIFY changed)
    Q_PROPERTY(double top READ top NOTIFY changed)
    Q_PROPERTY(bool alarming READ alarming NOTIFY changed)

public:
    using Words = std::function<QString(double)>;

    // grows: the top moves up when a value is higher.
    Meter(double bottom, double top, bool grows, Words words, QObject *parent = nullptr);

    bool available() const { return m_available; }
    QString text() const { return m_text; }
    QString note() const { return m_note; }
    QList<double> history() const { return m_history; }
    int length() const { return 60; }
    double bottom() const { return m_bottom; }
    double top() const;
    bool alarming() const { return m_alarming; }

    // The value index places before the newest, in words, or "" for none.
    Q_INVOKABLE QString wordsAt(int back) const;

    void add(double value, const QString &note, bool alarming = false);
    // The words, when they say more than the value.
    void add(double value, const QString &text, const QString &note);
    void setUnavailable();
    // There was a pause: the line starts again.
    void clear();

Q_SIGNALS:
    void changed();

private:
    const double m_bottom;
    const double m_top;
    const bool m_grows;
    const Words m_words;
    bool m_available = true;
    bool m_alarming = false;
    QString m_text;
    QString m_note;
    QList<double> m_history;
};
