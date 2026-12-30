// What a sensor said in the last minute, and the lines it makes in a graph.
#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QPolygonF>
#include <QVariantList>
#include <QtQmlIntegration>

class History : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("I2c has it")

    // How many readings there are; QML that names it is worked out again with
    // every reading.
    Q_PROPERTY(int size READ size NOTIFY changed)

public:
    using QObject::QObject;

    static constexpr qint64 Span = 60000;
    // Longer than this without a reading, and the line is broken.
    static constexpr qint64 Gap = 2500;

    int size() const { return int(m_moments.size()); }
    // All its values, at a time in milliseconds.
    void add(qint64 at, const QList<double> &values);
    void clear();

    // One value as lines in a graph of this size, the newest at the right.
    Q_INVOKABLE QList<QPolygonF> lines(int value, qreal width, qreal height, qreal low, qreal high) const;
    // From where to where a graph of these values goes: x is the lowest, y the
    // highest, and at least `least` is between them.
    Q_INVOKABLE QPointF range(const QList<int> &values, qreal least) const;

    // The lowest (x) and the highest (y) of a value; not a number without one.
    Q_INVOKABLE QPointF extent(int value) const;
    // One value against another, as lines in a square or not: `across` from the
    // left to the right, `up` from the bottom to the top.
    Q_INVOKABLE QVariantList trace(int across, int up, qreal width, qreal height, QPointF acrossRange,
                                       QPointF upRange) const;

Q_SIGNALS:
    void changed();

private:
    struct Moment
    {
        qint64 at;
        QList<double> values;
    };
    QList<Moment> m_moments;
};
