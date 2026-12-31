// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/system_stats.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bayu::shell {

namespace {

bool isPreferredThermalType(const std::string &type)
{
    return type == "x86_pkg_temp" || type == "k10temp" || type == "coretemp";
}

} // namespace

double SystemStatsMonitor::sampleCpu()
{
    std::ifstream stat("/proc/stat");
    if (!stat.is_open())
        return 0.0;
    std::string label;
    uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (!(stat >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal) || label != "cpu")
        return 0.0;

    const uint64_t totalIdle = idle + iowait;
    const uint64_t total = user + nice + system + totalIdle + irq + softirq + steal;
    if (!m_hasCpuBaseline || total <= m_prevTotal) {
        m_prevTotal = total;
        m_prevIdle = totalIdle;
        m_hasCpuBaseline = true;
        return 0.0;
    }

    const uint64_t dTotal = total - m_prevTotal;
    const uint64_t dIdle = totalIdle >= m_prevIdle ? totalIdle - m_prevIdle : 0;
    m_prevTotal = total;
    m_prevIdle = totalIdle;
    return dTotal > 0 ? std::clamp(100.0 * double(dTotal - dIdle) / double(dTotal), 0.0, 100.0) : 0.0;
}

void SystemStatsMonitor::sampleMemory()
{
    std::ifstream mem("/proc/meminfo");
    if (!mem.is_open())
        return;
    std::string key;
    uint64_t value = 0;
    std::string unit;
    uint64_t total = 0;
    uint64_t available = 0;
    while (mem >> key >> value >> unit) {
        if (key == "MemTotal:")
            total = value;
        else if (key == "MemAvailable:")
            available = value;
        if (total > 0 && available > 0)
            break;
    }
    m_stats.ramTotalKb = total;
    m_stats.ramAvailableKb = available;
    m_stats.ramPercent = total > 0 ? std::clamp(100.0 * double(total - available) / double(total), 0.0, 100.0) : 0.0;
}

std::optional<double> SystemStatsMonitor::sampleTemp() const
{
    std::error_code ec;
    const std::filesystem::path base("/sys/class/thermal");
    if (!std::filesystem::exists(base, ec))
        return std::nullopt;

    std::optional<double> fallback;
    for (const auto &entry : std::filesystem::directory_iterator(base, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("thermal_zone", 0) != 0)
            continue;
        std::ifstream typeFile(entry.path() / "type");
        std::ifstream tempFile(entry.path() / "temp");
        std::string type;
        double milliC = 0.0;
        if (!(tempFile >> milliC) || milliC <= 0.0)
            continue;
        const double celsius = milliC / 1000.0;
        if (typeFile >> type && isPreferredThermalType(type))
            return celsius;
        if (!fallback)
            fallback = celsius;
    }
    return fallback;
}

SystemStatsSnapshot SystemStatsMonitor::sample()
{
    m_stats.cpuPercent = sampleCpu();
    sampleMemory();
    m_stats.tempCelsius = sampleTemp();
    return m_stats;
}

std::string SystemStatsMonitor::formatPanelText(bool showTemp) const
{
    char buf[64] = {};
    if (showTemp && m_stats.tempCelsius) {
        std::snprintf(buf, sizeof(buf), "CPU %.0f%% · RAM %.0f%% · %.0f°C", m_stats.cpuPercent, m_stats.ramPercent,
                      *m_stats.tempCelsius);
    } else {
        std::snprintf(buf, sizeof(buf), "CPU %.0f%% · RAM %.0f%%", m_stats.cpuPercent, m_stats.ramPercent);
    }
    return buf;
}

} // namespace bayu::shell
