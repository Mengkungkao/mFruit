#include "meter.h"

#include <algorithm>

namespace {
// Above the highest value, when the top moves up for it.
constexpr double headroom = 1.15;
} // namespace

Meter::Meter(double bottom, double top, bool grows, Words words, QObject *parent)
    : QObject(parent)
    , m_bottom(bottom)
    , m_top(top)
    , m_grows(grows)
    , m_words(std::move(words))
{
}

double Meter::top() const
{
    if (!m_grows || m_history.isEmpty())
        return m_top;
    const double highest = *std::max_element(m_history.begin(), m_history.end());
    return highest > m_top ? highest * headroom : m_top;
}

QString Meter::wordsAt(int back) const
{
    return back >= 0 && back < m_history.size() ? m_words(m_history.at(m_history.size() - 1 - back)) : QString();
}

void Meter::add(double value, const QString &note, bool alarming)
{
    m_alarming = alarming;
    add(value, m_words(value), note);
}

void Meter::add(double value, const QString &text, const QString &note)
{
    m_available = true;
    m_text = text;
    m_note = note;
    m_history.append(value);
    while (m_history.size() > length())
        m_history.removeFirst();
    Q_EMIT changed();
}

void Meter::setUnavailable()
{
    if (!m_available)
        return;
    m_available = false;
    Q_EMIT changed();
}

void Meter::clear()
{
    m_history.clear();
    Q_EMIT changed();
}
