// An app in mFruit OS's own format in mFruit Store: mfruit-app installs, updates
// and removes it, as the person, without a password.
#pragma once

#include "mfruitapps.h"
#include "packagelogic.h"
#include "software.h"

class MFruitAppSoftware : public Software
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.package() gives them")

public:
    MFruitAppSoftware(const QString &id, const QString &name, MFruitApps *source, QObject *parent = nullptr);

    QString name() const override { return m_name; }
    State state() const override { return m_about.installed.isEmpty() ? Available : Installed; }
    Activity activity() const override { return m_activity; }
    QString version() const override { return state() == Installed ? m_about.installed : m_about.version; }
    QString newVersion() const override { return m_about.update ? m_about.version : QString(); }
    QString downloadSize() const override
    {
        return m_about.size > 0 && (state() != Installed || m_about.update) ? packagelogic::sizeText(m_about.size)
                                                                            : QString();
    }
    bool removable() const override { return state() == Installed; }
    // mfruit-app can be stopped at any step, and clears up the next time.
    bool canCancel() const override { return m_process != nullptr && m_activity == Installing; }
    QString problem() const override { return m_problem; }
    QString opens() const override { return state() == Installed ? m_id + QStringLiteral(".desktop") : QString(); }

    void look() override { m_source->refresh(false); }
    void install() override { act(Installing, {QStringLiteral("install"), QStringLiteral("--yes"), m_id}); }
    void update() override { act(Installing, {QStringLiteral("update"), QStringLiteral("--yes"), m_id}); }
    void remove() override { act(Removing, {QStringLiteral("uninstall"), m_id}); }
    void cancel() override;

private:
    void act(Activity activity, const QStringList &arguments);
    void ended(bool good);

    const QString m_id;
    const QString m_name;
    MFruitApps *const m_source;
    MFruitApps::App m_about;
    Activity m_activity = None;
    QString m_problem;
    bool m_cancelled = false;
    QProcess *m_process = nullptr;
};
