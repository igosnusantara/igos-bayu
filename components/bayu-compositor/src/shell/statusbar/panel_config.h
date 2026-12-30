// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <string>
#include <vector>

namespace bayu::shell {

struct SystemStatsConfig {
    bool enabled = true;
    int intervalMs = 2000;
    bool showTemp = true;
};

struct NetworkSpeedConfig {
    bool enabled = true;
    int intervalMs = 1000;
};

struct ClipboardConfig {
    bool enabled = true;
    int maxItems = 30;
    bool persistHistory = false;
};

struct CaffeineConfig {
    bool enabled = true;
};

struct NightLightConfig {
    bool enabled = false;
    int temperatureK = 4200;
    std::string schedule = "manual";
    std::string startTime = "19:00";
    std::string endTime = "06:00";
};

struct QuickScreenshotConfig {
    bool enabled = false;
    bool enableOcr = true;
};

struct PanelConfig {
    std::vector<std::string> order {
        "system-stats",
        "network-speed",
        "clipboard",
        "caffeine",
        "night-light",
        "quick-screenshot",
    };
    SystemStatsConfig systemStats;
    NetworkSpeedConfig networkSpeed;
    ClipboardConfig clipboard;
    CaffeineConfig caffeine;
    NightLightConfig nightLight;
    QuickScreenshotConfig quickScreenshot;

    // Resolves ~/.config/bayu/panel.toml (respecting XDG_CONFIG_HOME).
    static std::string userConfigPath();
    // Loads ~/.config/bayu/panel.toml, creating it with defaults if absent.
    static PanelConfig load();
    // Writes the current configuration to `path` (default: userConfigPath()).
    bool save(const std::string &path = {}) const;
};

} // namespace bayu::shell
