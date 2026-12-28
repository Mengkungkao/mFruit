// An app of Pi-Apps in mFruit Store. The plugin's script installs and removes
// it, as the person, and what the app's own script says is in output. That
// script runs commands as root, for which sudo asks for the password in a
// window of the plugin's: mFruit Store never sees it.
//
// It can be cancelled until the app's script begins.
#pragma once

#include "software.h"

#include <QTimer>

#include <functional>

class QProcess;

class PiAppsSoftware : public Software
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.package() gives them")

public:
    explicit PiAppsSoftware(const QString &name, QObject *parent = nullptr);

    QString name() const override { return m_name; }
    State state() const override { return m_state; }
    Activity activity() const override { return m_activity; }
    bool removable() const override { return m_removable; }
    bool canCancel() const override { return m_activity == Preparing || m_activity == Waiting; }
    QString problem() const override { return m_problem; }
    QString lastLine() const override { return m_lines.isEmpty() ? QString() : m_lines.last(); }
    QString output() const override { return m_lines.join(u'\n'); }
    QString opens() const override { return m_opens; }

    void look() override;
    void install() override { act(true); }
    void update() override { }
    void remove() override { act(false); }
    void cancel() override;

    // Gets Pi-Apps, or what is new in it, at most once a day; then() is told
    // whether something is.
    static void fetch(QObject *parent, const std::function<void(bool changed)> &then);

private:
    void act(bool install);
    void read();
    void said(const QString &line);
    void ended(int code);

    const QString m_name;
    State m_state = Available;
    Activity m_activity = None;
    bool m_removable = false;
    bool m_installing = false;
    QString m_opens;
    QString m_problem;
    // The last of what it said, and what has no end of line yet.
    QStringList m_lines;
    QByteArray m_rest;
    QProcess *m_process = nullptr;
    // A script can say hundreds of lines a second: the page hears less often.
    QTimer m_tell;
};
