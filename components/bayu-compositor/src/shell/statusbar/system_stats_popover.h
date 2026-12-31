// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_SYSTEM_STATS_POPOVER_H_
#define BAYU_SHELL_STATUSBAR_SYSTEM_STATS_POPOVER_H_

#include <memory>

#include "base/geometry.h"
#include "base/timer.h"
#include "shell/statusbar/system_stats.h"
#include "ui/view.h"
#include "ui/window.h"

namespace bayu::ui {
class ScrollView;
} // namespace bayu::ui

namespace bayu::shell {

class ShellWindow;

// Glassmorphism detail popover for the system-stats status bar applet.
class SystemStatsPopover
{
public:
    static constexpr int kWidth = 340;
    static constexpr double kRadius = 16.0;

    explicit SystemStatsPopover(SystemStatsMonitor &monitor);
    ~SystemStatsPopover();

    void toggle(ShellWindow *parent, const base::Point &position);
    void open(ShellWindow *parent, const base::Point &position);
    void close();
    bool isOpen() const { return m_open; }

private:
    class ContentView;

    void applyGlass();

    SystemStatsMonitor &m_monitor;
    std::unique_ptr<ui::Window> m_window;
    ShellWindow *m_parent = nullptr;
    ui::ScrollView *m_scroll = nullptr;
    ContentView *m_content = nullptr;
    base::Rect m_geometry;
    base::Timer m_timer;
    bool m_open = false;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_SYSTEM_STATS_POPOVER_H_
