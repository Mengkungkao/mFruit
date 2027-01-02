// The keyboard layouts there are, by name, for a list to choose from, from
// the list that xkb-data brings (rules/evdev.lst). A layout is written as
// GNOME's settings do, "au", or with its variant, "us+dvorak".
//
//     KeyboardLayouts { id: layouts }
//     ... layouts.name("au") ("English (Australian)"), layouts.matching("dvo")
#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class KeyboardLayouts : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit KeyboardLayouts(QObject *parent = nullptr);

    // Another list, for the tests.
    void setFile(const QString &path);

    // The layout's name; the layout itself when the list does not have it.
    Q_INVOKABLE QString name(const QString &layout) const;
    // { id, name } of the layouts, by name, with a word starting with each
    // word of query; all of them for "".
    Q_INVOKABLE QVariantList matching(const QString &query) const;
    // Whether the letters a to z can be typed with it, and so most passwords
    // and every command.
    Q_INVOKABLE static bool typesLatin(const QString &layout);

private:
    struct Layout {
        QString id;
        QString name;
        QStringList words;
    };

    void read() const;

    QString m_file;
    // Read when it is first asked for.
    mutable QList<Layout> m_layouts;
    mutable bool m_read = false;
};
