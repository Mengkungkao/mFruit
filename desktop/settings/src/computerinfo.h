// What computer this is and how warm it is, for the About page: the model
// from the device tree, the memory, the system's version, the kernel and the
// processor's temperature, read from the kernel's files and os-release.
//
//     ComputerInfo { id: computer }
//     ... computer.model, computer.temperature, computer.refresh()
//
// What a computer does not say is "": there is no list of boards here.
#pragma once

#include <QObject>
#include <QSysInfo>
#include <QtQml/qqmlregistration.h>

class ComputerInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString model READ model NOTIFY changed)
    Q_PROPERTY(QString memory READ memory NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    // The name it has now; a new one counts after a restart.
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    // The processor's, when it was last looked at.
    Q_PROPERTY(QString temperature READ temperature NOTIFY temperatureChanged)
    // The folder the files are in, for tests: /.
    Q_PROPERTY(QString root READ root WRITE setRoot NOTIFY changed)

public:
    explicit ComputerInfo(QObject *parent = nullptr);

    QString model() const { return m_model; }
    QString memory() const { return m_memory; }
    QString version() const { return m_version; }
    static QString kernel() { return QSysInfo::kernelVersion(); }
    static QString hostName() { return QSysInfo::machineHostName(); }
    QString temperature() const { return m_temperature; }
    QString root() const { return m_root; }
    void setRoot(const QString &root);

    // Reads the temperature again.
    Q_INVOKABLE void refresh();

    // The page's texts (ComputerLogic).
    Q_INVOKABLE static QString throttlingText(int flags);
    Q_INVOKABLE static QString throttlingAdvice(int flags);
    Q_INVOKABLE static QString nameProblem(const QString &name);

Q_SIGNALS:
    void changed();
    void temperatureChanged();

private:
    QByteArray read(const QString &path) const;
    QString findSensor() const;

    QString m_root = QStringLiteral("/");
    QString m_model;
    QString m_memory;
    QString m_version;
    QString m_sensor;
    QString m_temperature;
};
