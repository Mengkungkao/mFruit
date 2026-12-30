// The open windows as the compositor lists them, through the
// wlr-foreign-toplevel-management protocol, which the shell's dock uses too
// (desktop/shell/src/windows.h). Without the protocol there are none.
#pragma once

#include "appwindows.h"

#include <memory>

class WaylandWindows : public AppWindows
{
    Q_OBJECT

public:
    explicit WaylandWindows(QObject *parent = nullptr);
    ~WaylandWindows() override;

    QList<OpenWindow> windows() const override;
    void close(int id) override;

private:
    class Manager;
    class Handle;

    std::unique_ptr<Manager> m_manager;
    // Those that the compositor has said all about.
    QList<Handle *> m_handles;
    int m_lastId = 0;
};
