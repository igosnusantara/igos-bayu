// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "terminalwindow.h"

namespace bayu::base::dbus {
class Connection;
}

class TerminalSettings;

// Owns the terminal windows of this process. A tab dragged out of a window
// keeps its shell, so the window it lands in has to live in the same process.
class Windows
{
public:
    explicit Windows(TerminalSettings& settings, bayu::base::dbus::Connection* bus = nullptr);
    ~Windows();

    // A new window, shown.
    TerminalWindow* create(TerminalWindow::Options options);
    // Requests from another invocation of the terminal process.
    void newWindow(const std::string& activationToken = {}, const std::string& workdir = {},
                   const std::vector<std::string>& command = {});
    void newTab(const std::string& activationToken = {}, const std::string& workdir = {},
                const std::vector<std::string>& command = {});

    // Destroys the window once the event it was released in is over; the
    // application ends with its last window.
    void release(TerminalWindow* window);
    // Publishes the total number of tabs across this process to the Dock.
    void updateTabBadge();

    const std::vector<std::unique_ptr<TerminalWindow>>& windows() const { return m_windows; }

private:
    TerminalSettings& m_settings;
    bayu::base::dbus::Connection* m_bus;
    std::vector<std::unique_ptr<TerminalWindow>> m_windows;
};
