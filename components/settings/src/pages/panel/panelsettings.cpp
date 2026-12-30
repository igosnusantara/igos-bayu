// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pages/panel/panelsettings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace bayu::settings {

PanelSettings::PanelSettings()
{
    m_applets = {
        {"system-stats", "System Stats", true, 2000, true, 30, false},
        {"network-speed", "Network Speed", true, 1000, false, 30, false},
        {"clipboard", "Clipboard Manager", true, 0, false, 30, false},
        {"caffeine", "Caffeine (Keep Awake)", true, 0, false, 30, false},
        {"night-light", "Night Light", false, 0, false, 30, false, 4200, "manual", "19:00", "06:00", false},
        {"quick-screenshot", "Quick Screenshot & OCR", false, 0, false, 30, false, 4200, "manual", "19:00", "06:00", true},
    };
}

std::string PanelSettings::configPath()
{
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::string(xdg) + "/bayu/panel.toml";
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.config/bayu/panel.toml";
    return {};
}

void PanelSettings::load()
{
    const std::string path = configPath();
    if (path.empty())
        return;
    std::ifstream file(path);
    if (!file.is_open())
        return;

    std::string section;
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty())
            continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        for (auto &applet : m_applets) {
            if (section == "panel.applets." + applet.id && key.find("enabled") != std::string::npos)
                applet.enabled = val.find("true") != std::string::npos;
        }
    }
}

bool PanelSettings::save() const
{
    const std::string path = configPath();
    if (path.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    if (ec)
        return false;
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open())
        return false;

    out << "[panel.applets]\norder = [";
    for (size_t i = 0; i < m_applets.size(); ++i) {
        if (i > 0)
            out << ", ";
        out << '"' << m_applets[i].id << '"';
    }
    out << "]\n\n";

    for (const auto &a : m_applets) {
        out << "[panel.applets." << a.id << "]\n"
            << "enabled = " << (a.enabled ? "true" : "false") << "\n";
        if (a.id == "system-stats")
            out << "interval_ms = " << a.intervalMs << "\nshow_temp = " << (a.showTemp ? "true" : "false") << "\n";
        else if (a.id == "network-speed")
            out << "interval_ms = " << a.intervalMs << "\n";
        else if (a.id == "clipboard")
            out << "max_items = " << a.maxItems << "\npersist_history = " << (a.persistHistory ? "true" : "false") << "\n";
        else if (a.id == "night-light")
            out << "temperature_k = " << a.temperatureK
                << "\nschedule = \"" << a.schedule << "\"\nstart_time = \""
                << a.startTime << "\"\nend_time = \"" << a.endTime << "\"\n";
        else if (a.id == "quick-screenshot")
            out << "enable_ocr = " << (a.enableOcr ? "true" : "false") << "\n";
        out << "\n";
    }
    return out.good();
}

void PanelSettings::setEnabled(const std::string &id, bool enabled)
{
    for (auto &a : m_applets) {
        if (a.id == id) {
            a.enabled = enabled;
            return;
        }
    }
}

bool PanelSettings::moveUp(size_t index)
{
    if (index == 0 || index >= m_applets.size())
        return false;
    std::swap(m_applets[index - 1], m_applets[index]);
    return true;
}

bool PanelSettings::moveDown(size_t index)
{
    if (index + 1 >= m_applets.size())
        return false;
    std::swap(m_applets[index], m_applets[index + 1]);
    return true;
}

} // namespace bayu::settings
