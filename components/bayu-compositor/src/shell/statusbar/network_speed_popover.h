// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_NETWORK_SPEED_POPOVER_H_
#define BAYU_SHELL_STATUSBAR_NETWORK_SPEED_POPOVER_H_

#include <memory>

#include "base/geometry.h"
#include "base/timer.h"
#include "shell/statusbar/network_speed.h"
#include "ui/view.h"
#include "ui/window.h"

namespace bayu::shell {

class ShellWindow;

// Glassmorphism popover for the network-speed status bar applet.
class NetworkSpeedPopover
{
public:
    static constexpr int kWidth = 340;
    static constexpr int kHeight = 316;

    explicit NetworkSpeedPopover(NetworkSpeedMonitor &monitor);
    ~NetworkSpeedPopover();

    void toggle(ShellWindow *parent, const base::Point &position);
    void open(ShellWindow *parent, const base::Point &position);
    void close();
    bool isOpen() const { return m_open; }

private:
    class ContentView;

    NetworkSpeedMonitor &m_monitor;
    std::unique_ptr<ui::Window> m_window;
    ShellWindow *m_parent = nullptr;
    ContentView *m_content = nullptr;
    base::Timer m_timer;
    bool m_open = false;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_NETWORK_SPEED_POPOVER_H_
