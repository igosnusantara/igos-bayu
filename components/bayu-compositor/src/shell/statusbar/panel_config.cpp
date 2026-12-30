// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/panel_config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bayu::shell {

namespace {

std::string trim(const std::string &s)
{
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
        ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
        --end;
    return s.substr(start, end - start);
}

std::string stripComment(const std::string &line)
{
    bool inQuote = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"')
            inQuote = !inQuote;
        else if (line[i] == '#' && !inQuote)
            return line.substr(0, i);
    }
    return line;
}

bool parseBool(const std::string &value, bool fallback)
{
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (lower == "true" || lower == "1" || lower == "yes")
        return true;
    if (lower == "false" || lower == "0" || lower == "no")
        return false;
    return fallback;
}

int parseInt(const std::string &value, int fallback, int minValue, int maxValue)
{
    try {
        const int parsed = std::stoi(value);
        return std::clamp(parsed, minValue, maxValue);
    } catch (...) {
        return fallback;
    }
}

std::vector<std::string> parseStringArray(const std::string &value)
{
    std::vector<std::string> items;
    const size_t open = value.find('[');
    const size_t close = value.rfind(']');
    if (open == std::string::npos || close == std::string::npos || close <= open)
        return items;
    std::string body = value.substr(open + 1, close - open - 1);
    std::stringstream ss(body);
    std::string token;
    while (std::getline(ss, token, ',')) {
        token = trim(token);
        if (token.size() >= 2 && token.front() == '"' && token.back() == '"')
            token = token.substr(1, token.size() - 2);
        if (!token.empty())
            items.push_back(std::move(token));
    }
    return items;
}

void parseTomlStream(std::istream &in, PanelConfig &cfg)
{
    std::string section;
    std::string raw;
    while (std::getline(in, raw)) {
        const std::string line = trim(stripComment(raw));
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
        const std::string val = trim(line.substr(eq + 1));

        if (section == "panel.applets" && key == "order") {
            auto parsed = parseStringArray(val);
            if (!parsed.empty())
                cfg.order = std::move(parsed);
        } else if (section == "panel.applets.system-stats") {
            if (key == "enabled")
                cfg.systemStats.enabled = parseBool(val, cfg.systemStats.enabled);
            else if (key == "interval_ms")
                cfg.systemStats.intervalMs = parseInt(val, cfg.systemStats.intervalMs, 500, 60000);
            else if (key == "show_temp")
                cfg.systemStats.showTemp = parseBool(val, cfg.systemStats.showTemp);
        } else if (section == "panel.applets.network-speed") {
            if (key == "enabled")
                cfg.networkSpeed.enabled = parseBool(val, cfg.networkSpeed.enabled);
            else if (key == "interval_ms")
                cfg.networkSpeed.intervalMs = parseInt(val, cfg.networkSpeed.intervalMs, 500, 60000);
        } else if (section == "panel.applets.clipboard") {
            if (key == "enabled")
                cfg.clipboard.enabled = parseBool(val, cfg.clipboard.enabled);
            else if (key == "max_items")
                cfg.clipboard.maxItems = parseInt(val, cfg.clipboard.maxItems, 5, 200);
            else if (key == "persist_history")
                cfg.clipboard.persistHistory = parseBool(val, cfg.clipboard.persistHistory);
        } else if (section == "panel.applets.caffeine") {
            if (key == "enabled")
                cfg.caffeine.enabled = parseBool(val, cfg.caffeine.enabled);
        } else if (section == "panel.applets.night-light") {
            if (key == "enabled")
                cfg.nightLight.enabled = parseBool(val, cfg.nightLight.enabled);
            else if (key == "temperature_k")
                cfg.nightLight.temperatureK = parseInt(val, cfg.nightLight.temperatureK, 3500, 6500);
            else if (key == "schedule")
                cfg.nightLight.schedule = (val.size() >= 2 && val.front() == '"' && val.back() == '"')
                        ? val.substr(1, val.size() - 2) : val;
            else if (key == "start_time")
                cfg.nightLight.startTime = (val.size() >= 2 && val.front() == '"' && val.back() == '"')
                        ? val.substr(1, val.size() - 2) : val;
            else if (key == "end_time")
                cfg.nightLight.endTime = (val.size() >= 2 && val.front() == '"' && val.back() == '"')
                        ? val.substr(1, val.size() - 2) : val;
        } else if (section == "panel.applets.quick-screenshot") {
            if (key == "enabled")
                cfg.quickScreenshot.enabled = parseBool(val, cfg.quickScreenshot.enabled);
            else if (key == "enable_ocr")
                cfg.quickScreenshot.enableOcr = parseBool(val, cfg.quickScreenshot.enableOcr);
        }
    }
}

} // namespace

std::string PanelConfig::userConfigPath()
{
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::string(xdg) + "/bayu/panel.toml";
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.config/bayu/panel.toml";
    return {};
}

PanelConfig PanelConfig::load()
{
    PanelConfig cfg;
    const std::string path = userConfigPath();
    if (!path.empty()) {
        std::ifstream file(path);
        if (file.is_open()) {
            parseTomlStream(file, cfg);
            return cfg;
        }
    }

    // Fallback to system template if present, then materialize user config.
    std::ifstream sysFile("/usr/share/bayu-compositor/applets/panel.toml");
    if (sysFile.is_open())
        parseTomlStream(sysFile, cfg);
    if (!path.empty())
        cfg.save(path);
    return cfg;
}

bool PanelConfig::save(const std::string &pathOverride) const
{
    const std::string path = pathOverride.empty() ? userConfigPath() : pathOverride;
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
    for (size_t i = 0; i < order.size(); ++i) {
        if (i > 0)
            out << ", ";
        out << '"' << order[i] << '"';
    }
    out << "]\n\n"
        << "[panel.applets.system-stats]\n"
        << "enabled = " << (systemStats.enabled ? "true" : "false") << "\n"
        << "interval_ms = " << systemStats.intervalMs << "\n"
        << "show_temp = " << (systemStats.showTemp ? "true" : "false") << "\n\n"
        << "[panel.applets.network-speed]\n"
        << "enabled = " << (networkSpeed.enabled ? "true" : "false") << "\n"
        << "interval_ms = " << networkSpeed.intervalMs << "\n\n"
        << "[panel.applets.clipboard]\n"
        << "enabled = " << (clipboard.enabled ? "true" : "false") << "\n"
        << "max_items = " << clipboard.maxItems << "\n"
        << "persist_history = " << (clipboard.persistHistory ? "true" : "false") << "\n\n"
        << "[panel.applets.caffeine]\n"
        << "enabled = " << (caffeine.enabled ? "true" : "false") << "\n\n"
        << "[panel.applets.night-light]\n"
        << "enabled = " << (nightLight.enabled ? "true" : "false") << "\n"
        << "temperature_k = " << nightLight.temperatureK << "\n"
        << "schedule = \"" << nightLight.schedule << "\"\n"
        << "start_time = \"" << nightLight.startTime << "\"\n"
        << "end_time = \"" << nightLight.endTime << "\"\n\n"
        << "[panel.applets.quick-screenshot]\n"
        << "enabled = " << (quickScreenshot.enabled ? "true" : "false") << "\n"
        << "enable_ocr = " << (quickScreenshot.enableOcr ? "true" : "false") << "\n";
    return out.good();
}

} // namespace bayu::shell
