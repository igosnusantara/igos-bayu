// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <string>
#include <vector>

namespace bayu::settings {

struct PanelAppletEntry {
    std::string id;
    std::string title;
    bool enabled = true;
    int intervalMs = 2000;
    bool showTemp = true;
    int maxItems = 30;
    bool persistHistory = false;
    int temperatureK = 4200;
    std::string schedule = "manual";
    std::string startTime = "19:00";
    std::string endTime = "06:00";
    bool enableOcr = true;
};

// Reads and writes ~/.config/bayu/panel.toml for Settings -> Desktop & Panel.
class PanelSettings
{
public:
    PanelSettings();

    void load();
    bool save() const;

    const std::vector<PanelAppletEntry> &applets() const { return m_applets; }
    void setEnabled(const std::string &id, bool enabled);
    bool moveUp(size_t index);
    bool moveDown(size_t index);

    static std::string configPath();

private:
    std::vector<PanelAppletEntry> m_applets;
};

} // namespace bayu::settings
