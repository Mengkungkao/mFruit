// The app or service whose details are open.
#pragma once

#include "activitylist.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

class Chosen : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Activity has it")
    // One is chosen, and runs.
    Q_PROPERTY(bool there READ there NOTIFY changed)
    Q_PROPERTY(QString key READ key NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QString glyph READ glyph NOTIFY changed)
    Q_PROPERTY(QString who READ who NOTIFY changed)
    Q_PROPERTY(QString about READ about NOTIFY changed)
    Q_PROPERTY(QString cpuText READ cpuText NOTIFY changed)
    Q_PROPERTY(QString memoryText READ memoryText NOTIFY changed)
    Q_PROPERTY(QString runningText READ runningText NOTIFY changed)
    Q_PROPERTY(bool canQuit READ canQuit NOTIFY changed)
    // Why it cannot be quit, or "".
    Q_PROPERTY(QString whyNot READ whyNot NOTIFY changed)
    // It has a window that can be closed.
    Q_PROPERTY(bool hasWindow READ hasWindow NOTIFY changed)
    // It was asked to quit.
    Q_PROPERTY(bool asked READ asked NOTIFY changed)
    Q_PROPERTY(ActivityList *processes READ processes CONSTANT)

public:
    explicit Chosen(QObject *parent = nullptr);

    bool there() const { return m_there; }
    QString key() const { return m_there ? m_entry.key : QString(); }
    QString name() const { return m_entry.name; }
    QString icon() const { return m_entry.icon; }
    QString glyph() const { return m_entry.glyph; }
    QString who() const { return m_entry.who; }
    QString about() const { return m_entry.about; }
    QString cpuText() const;
    QString memoryText() const;
    QString runningText() const;
    bool canQuit() const { return m_there && m_entry.canQuit; }
    QString whyNot() const;
    bool hasWindow() const { return m_hasWindow; }
    bool asked() const { return m_asked; }
    ActivityList *processes() const { return m_processes; }

    const Entry &entry() const { return m_entry; }
    void set(const Entry &entry, bool hasWindow);
    void setHasWindow(bool hasWindow);
    void setAsked();
    // None is chosen. The words stay, for a sheet that is still sliding away.
    void clear();

Q_SIGNALS:
    void changed();

private:
    Entry m_entry;
    bool m_there = false;
    bool m_hasWindow = false;
    bool m_asked = false;
    ActivityList *m_processes;
};
