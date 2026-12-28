// The board, as mfruitos-hardware tells it (org.mfruitos.Hardware1.Board on
// the session bus): the pins of its header, and its I2C bus.
#pragma once

#include "pinlist.h"

#include <QList>
#include <QObject>
#include <QString>

class Board : public QObject
{
    Q_OBJECT

public:
    explicit Board(QObject *parent = nullptr);

    // Asks for all of it; answered() when it is there.
    void ask();

    // Empty on a board that mFruit OS has no profile of.
    const QList<PinList::Pin> &header() const { return m_header; }
    // The number of the I2C bus on the header; -1 while it is off.
    int i2cBus() const { return m_i2cBus; }
    // Why there is no answer, or "".
    QString problem() const { return m_problem; }

Q_SIGNALS:
    void answered();

private:
    QList<PinList::Pin> m_header;
    int m_i2cBus = -1;
    QString m_problem;
    bool m_asking = false;
};
