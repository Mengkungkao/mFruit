// The windows as the person chose them on Settings' Desktop & Dock page
// (DeskChoices): the shell writes labwc's part into the person's own rc.xml,
// as InputSettings does for the mouse, and has labwc read it again:
//
//   <mouse>     a <context name="Title"> with what a double-click does
//   <snapping>  <range>: 0 for a window that is dragged to an edge and stays
//
// Each is written once it was chosen; until then labwc's own holds.
#pragma once

#include "deskchoices.h"

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <optional>

class WindowSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    static constexpr int settleMs = 60;

    explicit WindowSettings(QObject *parent = nullptr);

    // rc.xml with these, public for the tests; nothing when it is not XML.
    static std::optional<QByteArray> withDoubleClick(const QByteArray &rcxml, const QString &what);
    static std::optional<QByteArray> withEdgeSplit(const QByteArray &rcxml, bool on);

private:
    void apply();

    DeskChoices m_choices;
    QTimer m_settle;
    QString m_doubleClick;
    bool m_edgeSplit = true;
    bool m_started = false;
};
