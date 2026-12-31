// A password on its way from the field to PAM. There is one copy of it, which
// is overwritten when this goes. Qt's own text field may keep pieces of what
// was typed until the program ends, which it does once the password is right.
#pragma once

#include <QByteArray>
#include <QString>

#include <cstring>
#include <utility>

class Secret
{
public:
    Secret() = default;
    ~Secret() { wipe(); }
    Secret(const Secret &) = delete;
    Secret &operator=(const Secret &) = delete;
    Secret(Secret &&other) noexcept { m_bytes.swap(other.m_bytes); }
    Secret &operator=(Secret &&other) noexcept
    {
        if (this != &other) {
            wipe();
            m_bytes.swap(other.m_bytes);
        }
        return *this;
    }

    // Takes the text away: it is empty afterwards.
    static Secret from(QString &text)
    {
        Secret secret;
        secret.m_bytes = text.toUtf8();
        if (text.isDetached())
            explicit_bzero(text.data(), size_t(text.size()) * sizeof(QChar));
        text.clear();
        return secret;
    }

    const QByteArray &bytes() const { return m_bytes; }

private:
    void wipe()
    {
        if (!m_bytes.isEmpty())
            explicit_bzero(m_bytes.data(), size_t(m_bytes.size()));
        m_bytes.clear();
    }

    QByteArray m_bytes;
};
