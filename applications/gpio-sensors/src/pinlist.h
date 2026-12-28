// The pins of the board's header, in order: what each is (from
// mfruitos-hardware), how it is now and who has it (from the helper), and what
// this app does with it.
#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>

class PinList : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Bench has it")

public:
    struct Pin {
        // On the header, from 1.
        int number = 0;
        QString name;
        // -1 for power and ground.
        int gpio = -1;
        QStringList functions = {};

        // How it is: high (1), low (0), or not known (-1).
        int level = -1;
        QString mode = {};
        QString function = {};
        QString user = {};
        // What this app does with it, as the helper says; empty when nothing.
        QVariantMap mine = {};
        // The last program for it.
        QString file = {};
        QString program = {};
    };

    enum Role {
        NumberRole = Qt::UserRole + 1,
        NameRole,
        // power, ground, free, mine, locked; unknown before the first look
        StateRole,
        LevelRole,
        // output, blink, pwm or input
        AsRole,
        // PWM's, from 0 to 1
        ValueRole,
    };

    using QAbstractListModel::QAbstractListModel;

    void setHeader(const QList<Pin> &pins);
    // How pins are: {"17": {"level", "mode", "function", "user"}}.
    void look(const QJsonObject &pins);
    void setMine(int gpio, const QVariantMap &mine);
    void setProgram(int gpio, const QString &file, const QString &program);

    QList<int> gpios() const;
    // Those this app has.
    QList<int> mine() const;
    // Everything about the pin with this number on the header: number, name,
    // gpio, functions ("SDA"), state, lock, user, level, as and its settings,
    // file, program. Empty when there is none.
    //
    // lock is why it is locked: i2c, spi, serial, hat, function (some other
    // hardware is on it) or program.
    QVariantMap pin(int number) const;
    QVariantMap pinOfGpio(int gpio) const;
    // The number of the first pin with this function; 0 for none.
    int withFunction(const QString &function) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void pinChanged(int number);

private:
    int rowOf(int gpio) const;
    void changed(int row);

    QList<Pin> m_pins;
};
