// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_PANEL_CONFIG_H_
#define BAYU_SHELL_STATUSBAR_PANEL_CONFIG_H_

#include <map>
#include <string>
#include <vector>

namespace bayu::shell {

struct AppletConfig
{
    bool enabled = true;
    int intervalMs = 1000;
    bool showTemp = true;
    int maxItems = 30;
    bool persistHistory = false;
};

// Declarative configuration backed by ~/.config/bayu/panel.toml.
// Automatically created with defaults when missing.
struct PanelConfig
{
    static constexpr const char *kSystemAppletsDir = "/usr/share/bayu-compositor/applets/";
    static constexpr const char *kSystemStatsId = "system-stats";
    static constexpr const char *kNetworkSpeedId = "network-speed";
    static constexpr const char *kClipboardId = "clipboard";
    static constexpr const char *kCaffeineId = "caffeine";

    static std::vector<std::string> defaultOrder();
    std::vector<std::string> order = defaultOrder();
    std::map<std::string, AppletConfig> applets = {
            {kSystemStatsId, AppletConfig{.enabled = true, .intervalMs = 2000, .showTemp = true}},
            {kNetworkSpeedId, AppletConfig{.enabled = true, .intervalMs = 1000}},
            {kClipboardId, AppletConfig{.enabled = true, .maxItems = 30, .persistHistory = false}},
            {kCaffeineId, AppletConfig{.enabled = true}},
    };

    static std::string defaultPath();
    static std::string userAppletsDir();

    static PanelConfig load(const std::string &path = {});
    bool save(const std::string &path = {}) const;

    bool isEnabled(const std::string &id) const;
    int intervalMs(const std::string &id) const;
    void setEnabled(const std::string &id, bool enabled);
    void setIntervalMs(const std::string &id, int ms);
    void setOrder(std::vector<std::string> newOrder);
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_PANEL_CONFIG_H_
