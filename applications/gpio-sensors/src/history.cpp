#include "history.h"

#include <algorithm>
#include <limits>

void History::add(qint64 at, const QList<double> &values)
{
    m_moments.append({at, values});
    while (m_moments.first().at < at - Span)
        m_moments.removeFirst();
    Q_EMIT changed();
}

void History::clear()
{
    if (m_moments.isEmpty())
        return;
    m_moments.clear();
    Q_EMIT changed();
}

QList<QPolygonF> History::lines(int value, qreal width, qreal height, qreal low, qreal high) const
{
    QList<QPolygonF> lines;
    QPolygonF line;
    const auto end = [&lines, &line] {
        if (line.size() > 1)
            lines.append(line);
        line.clear();
    };
    qint64 before = 0;
    for (const Moment &moment : m_moments) {
        if (value < 0 || value >= moment.values.size())
            continue;
        if (moment.at - before > Gap)
            end();
        before = moment.at;
        const qreal part = std::clamp((moment.values.at(value) - low) / std::max(high - low, 1e-9), 0.0, 1.0);
        // Half of the line's width stays inside at the top and the bottom.
        line.append({width - (m_moments.last().at - moment.at) * width / Span, height - 1 - part * (height - 2)});
    }
    end();
    return lines;
}

QPointF History::range(const QList<int> &values, qreal least) const
{
    qreal low = std::numeric_limits<qreal>::max();
    qreal high = std::numeric_limits<qreal>::lowest();
    for (const Moment &moment : m_moments) {
        for (int value : values) {
            if (value < 0 || value >= moment.values.size())
                continue;
            low = std::min(low, moment.values.at(value));
            high = std::max(high, moment.values.at(value));
        }
    }
    if (low > high)
        return {-least / 2, least / 2};
    const qreal middle = (low + high) / 2;
    const qreal half = std::max(least, (high - low) * 1.1) / 2;
    return {middle - half, middle + half};
}
