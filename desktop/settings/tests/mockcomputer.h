// The files that ComputerInfo reads, in a folder that stands for /: a
// Raspberry Pi 4 with 4 GB and mFruit OS. A test changes what it wants.
#pragma once

#include <QDir>
#include <QFile>
#include <QObject>
#include <QTemporaryDir>

class MockComputer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString root READ root CONSTANT)

public:
    explicit MockComputer(QObject *parent = nullptr)
        : QObject(parent)
    {
        reset();
    }

    QString root() const { return m_dir.path(); }

    Q_INVOKABLE void reset()
    {
        write(QStringLiteral("proc/device-tree/model"), QByteArray("Raspberry Pi 4 Model B Rev 1.5\0", 31));
        write(QStringLiteral("proc/meminfo"), "MemTotal:        3881584 kB\nMemFree:          100 kB\n");
        write(QStringLiteral("etc/os-release"), "PRETTY_NAME=\"mFruit OS 0.1 (Acerola)\"\nNAME=\"mFruit OS\"\n"
                                                "VERSION_ID=\"0.1\"\nVERSION=\"0.1 (Acerola)\"\nID=mfruitos\n"
                                                "ID_LIKE=debian\n");
        write(QStringLiteral("sys/class/thermal/thermal_zone0/type"), "cpu-thermal\n");
        setTemperature(48199);
    }

    // The processor's, in thousandths of a degree, as the kernel gives it.
    Q_INVOKABLE void setTemperature(int thousandths)
    {
        write(QStringLiteral("sys/class/thermal/thermal_zone0/temp"), QByteArray::number(thousandths) + '\n');
    }

    void write(const QString &path, const QByteArray &data)
    {
        const QString file = m_dir.filePath(path);
        QDir().mkpath(QFileInfo(file).path());
        QFile out(file);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size())
            qFatal("cannot write %s", qPrintable(file));
    }

    void remove(const QString &path) { QDir(m_dir.filePath(path)).removeRecursively(), QFile::remove(m_dir.filePath(path)); }

private:
    QTemporaryDir m_dir;
};
