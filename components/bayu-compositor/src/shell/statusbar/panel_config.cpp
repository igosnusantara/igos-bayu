// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/panel_config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bayu::shell {

namespace {

std::string trim(std::string s)
{
    auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && isSpace(static_cast<unsigned char>(s.front())))
        s.erase(s.begin());
    while (!s.empty() && isSpace(static_cast<unsigned char>(s.back())))
        s.pop_back();
    return s;
}

std::string stripComment(const std::string &line)
{
    bool inQuotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"')
            inQuotes = !inQuotes;
        else if (line[i] == '#' && !inQuotes)
            return line.substr(0, i);
    }
    return line;
}

std::vector<std::string> parseStringArray(const std::string &raw)
{
    std::vector<std::string> out;
    const size_t open = raw.find('[');
    const size_t close = raw.rfind(']');
    if (open == std::string::npos || close == std::string::npos || close <= open)
        return out;
    std::string inner = raw.substr(open + 1, close - open - 1);
    std::stringstream ss(inner);
    std::string item;
    while (std::getline(ss, item, ',')) {
        item = trim(item);
        if (item.size() >= 2 && item.front() == '"' && item.back() == '"')
            item = item.substr(1, item.size() - 2);
        if (!item.empty())
            out.push_back(std::move(item));
    }
    return out;
}

std::string configHome()
{
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return xdg;
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.config";
    return "/tmp";
}

std::string dataHome()
{
    if (const char *xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
        return xdg;
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.local/share";
    return "/tmp";
}

} // namespace

std::vector<std::string> PanelConfig::defaultOrder()
{
    return {kNetworkSpeedId, kSystemStatsId, kClipboardId, kCaffeineId};
}

std::string PanelConfig::defaultPath()
{
    return configHome() + "/bayu/panel.toml";
}

std::string PanelConfig::userAppletsDir()
{
    return dataHome() + "/bayu-compositor/applets/";
}

PanelConfig PanelConfig::load(const std::string &path)
{
    const std::string filePath = path.empty() ? defaultPath() : path;
    PanelConfig config;
    std::ifstream in(filePath);
    if (!in.is_open()) {
        // Auto-create with defaults so users and Settings have a declarative file.
        config.save(filePath);
        return config;
    }

    std::string section;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(stripComment(line));
        if (line.empty())
            continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));

        if (section == "panel.applets" && key == "order") {
            auto parsed = parseStringArray(value);
            if (!parsed.empty())
                config.order = std::move(parsed);
            continue;
        }
        constexpr const char *kPrefix = "panel.applets.";
        if (section.rfind(kPrefix, 0) == 0) {
            const std::string id = section.substr(std::char_traits<char>::length(kPrefix));
            if (id.empty())
                continue;
            AppletConfig &applet = config.applets[id];
            if (key == "enabled") {
                applet.enabled = (value == "true" || value == "1");
            } else if (key == "interval_ms") {
                try {
                    applet.intervalMs = std::clamp(std::stoi(value), 500, 10000);
                } catch (...) {
                    applet.intervalMs = 1000;
                }
            } else if (key == "show_temp") {
                applet.showTemp = (value == "true" || value == "1");
            } else if (key == "max_items") {
                try {
                    applet.maxItems = std::clamp(std::stoi(value), 5, 100);
                } catch (...) {
                    applet.maxItems = 30;
                }
            } else if (key == "persist_history") {
                applet.persistHistory = (value == "true" || value == "1");
            }
        }
    }
    config.setOrder(std::move(config.order));
    return config;
}

bool PanelConfig::save(const std::string &path) const
{
    const std::string filePath = path.empty() ? defaultPath() : path;
    std::error_code ec;
    const std::filesystem::path p(filePath);
    if (p.has_parent_path())
        std::filesystem::create_directories(p.parent_path(), ec);

    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open())
        return false;

    out << "[panel.applets]\n";
    out << "order = [";
    for (size_t i = 0; i < order.size(); ++i) {
        if (i > 0)
            out << ", ";
        out << '"' << order[i] << '"';
    }
    out << "]\n";

    for (const auto &[id, cfg] : applets) {
        out << "\n[panel.applets." << id << "]\n";
        out << "enabled = " << (cfg.enabled ? "true" : "false") << "\n";
        if (id == kSystemStatsId) {
            out << "interval_ms = " << std::clamp(cfg.intervalMs, 500, 10000) << "\n";
            out << "show_temp = " << (cfg.showTemp ? "true" : "false") << "\n";
        } else if (id == kNetworkSpeedId) {
            out << "interval_ms = " << std::clamp(cfg.intervalMs, 500, 10000) << "\n";
        } else if (id == kClipboardId) {
            out << "max_items = " << std::clamp(cfg.maxItems, 5, 100) << "\n";
            out << "persist_history = " << (cfg.persistHistory ? "true" : "false") << "\n";
        }
    }
    return out.good();
}

bool PanelConfig::isEnabled(const std::string &id) const
{
    const auto it = applets.find(id);
    return it == applets.end() ? false : it->second.enabled;
}

int PanelConfig::intervalMs(const std::string &id) const
{
    const auto it = applets.find(id);
    return it == applets.end() ? 1000 : std::clamp(it->second.intervalMs, 500, 10000);
}

void PanelConfig::setEnabled(const std::string &id, bool enabled)
{
    applets[id].enabled = enabled;
}

void PanelConfig::setIntervalMs(const std::string &id, int ms)
{
    applets[id].intervalMs = std::clamp(ms, 500, 10000);
}

void PanelConfig::setOrder(std::vector<std::string> newOrder)
{
    const std::vector<std::string> defaults = defaultOrder();
    std::vector<std::string> normalized;
    for (const std::string &id : newOrder) {
        if (std::find(defaults.begin(), defaults.end(), id) != defaults.end()
            && std::find(normalized.begin(), normalized.end(), id) == normalized.end())
            normalized.push_back(id);
    }
    for (const std::string &id : defaults) {
        if (std::find(normalized.begin(), normalized.end(), id) == normalized.end())
            normalized.push_back(id);
    }
    order = std::move(normalized);
}

} // namespace bayu::shell
