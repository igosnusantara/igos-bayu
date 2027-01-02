// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>
#include <vector>

#include "base/dbus.h"

namespace settings {

// The dock's settings and the desktop's layout: read from the shell's file,
// changed through the dock and the status bar, which own that file.
class DockSettings
{
public:
    DockSettings();

    int iconSize() const { return m_iconSize; }
    void setIconSize(int size);

    // 0 left, 1 bottom, 2 right.
    int direction() const { return m_direction; }
    void setDirection(int direction);

    // 0 always shown, 1 always hidden, 2 smart hide.
    int visibility() const { return m_visibility; }
    void setVisibility(int visibility);

    double glassTint() const { return m_glassTint; }
    void setGlassTint(double tint);

    bool minimizedArea() const { return m_minimizedArea; }
    void setMinimizedArea(bool enabled);

    // Shell/Layout: 0 the top bar with the dock, 1 the panel alone.
    int layout() const { return m_layout; }
    void setLayout(int layout);
    // The panel's: off the screen's edge while no window is open, its icon
    // size (32 or 36) and its glass.
    bool panelFloating() const { return m_panelFloating; }
    void setPanelFloating(bool floating);
    int panelIconSize() const { return m_panelIconSize; }
    void setPanelIconSize(int size);
    double panelGlassTint() const { return m_panelGlassTint; }
    void setPanelGlassTint(double tint);
    bool panelBackgroundEnabled() const { return m_panelBackgroundEnabled; }
    void setPanelBackgroundEnabled(bool enabled);
    // ~/.config/bayu/panel.toml applet settings.
    bool networkSpeedEnabled() const { return m_networkSpeedEnabled; }
    void setNetworkSpeedEnabled(bool enabled);
    int networkSpeedIntervalMs() const { return m_networkSpeedIntervalMs; }
    void setNetworkSpeedIntervalMs(int intervalMs);
    bool appletEnabled(const std::string &id) const;
    void setAppletEnabled(const std::string& id, bool enabled);
    const std::vector<std::string>& appletOrder() const { return m_appletOrder; }
    void setAppletOrder(const std::vector<std::string>& order);
    // The open applications as icons (false) or a button with each window's title.
    bool panelWindowTitles() const { return m_panelWindowTitles; }
    void setPanelWindowTitles(bool titles);

private:
    bayu::base::dbus::Proxy m_dock;
    bayu::base::dbus::Proxy m_statusbar;
    int m_layout = 0;
    bool m_panelFloating = true;
    int m_panelIconSize = 36;
    double m_panelGlassTint = 0.5;
    bool m_panelBackgroundEnabled = true;
    bool m_networkSpeedEnabled = true;
    std::vector<std::string> m_appletOrder = {"network-speed", "system-stats", "clipboard", "caffeine"};
    int m_networkSpeedIntervalMs = 1000;
    bool m_panelWindowTitles = false;
    int m_iconSize = 0;
    int m_direction = 0;
    int m_visibility = 0;
    double m_glassTint = 0.5;
    bool m_minimizedArea = true;
};

} // namespace settings
