// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/system_stats_monitor.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bayu::shell {

namespace fs = std::filesystem;

namespace {

bool isPreferredSensor(const std::string &name)
{
    return name == "x86_pkg_temp" || name == "k10temp" || name == "coretemp";
}

bool readFirstLine(const fs::path &path, std::string &out)
{
    std::ifstream file(path);
    if (!file.is_open())
        return false;
    return static_cast<bool>(std::getline(file, out));
}

bool readMillidegrees(const fs::path &path, double &celsius)
{
    std::string line;
    if (!readFirstLine(path, line))
        return false;
    try {
        const double raw = std::stod(line);
        if (raw <= 0.0)
            return false;
        celsius = raw / 1000.0;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

SystemStatsMonitor::SystemStatsMonitor(int intervalMs, bool showTemp)
    : m_intervalMs(std::clamp(intervalMs, 500, 60000))
    , m_showTemp(showTemp)
{
    m_timer.onTimeout = [this] {
        if (!m_paused)
            sample();
    };
}

void SystemStatsMonitor::setIntervalMs(int intervalMs)
{
    m_intervalMs = std::clamp(intervalMs, 500, 60000);
    if (!m_paused)
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void SystemStatsMonitor::setShowTemp(bool showTemp)
{
    m_showTemp = showTemp;
    if (!showTemp) {
        m_snapshot.hasTemp = false;
        m_snapshot.tempCelsius = 0.0;
    }
}

void SystemStatsMonitor::setPaused(bool paused)
{
    m_paused = paused;
    if (paused)
        m_timer.stop();
    else
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void SystemStatsMonitor::start()
{
    sample();
    if (!m_paused)
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void SystemStatsMonitor::stop()
{
    m_timer.stop();
}

void SystemStatsMonitor::sample()
{
    readCpu();
    readMemory();
    readLoadAvg();
    if (m_showTemp)
        readTemperature();
    updated();
}

void SystemStatsMonitor::readCpu()
{
    std::ifstream file("/proc/stat");
    if (!file.is_open())
        return;

    std::string line;
    std::vector<CpuSample> cores;
    CpuSample totalSample;
    bool gotTotal = false;

    while (std::getline(file, line)) {
        if (line.rfind("cpu", 0) != 0)
            break;
        std::istringstream ss(line);
        std::string label;
        uint64_t user = 0, nice = 0, system = 0, idle = 0;
        uint64_t iowait = 0, irq = 0, softirq = 0, steal = 0;
        ss >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
        const uint64_t idleAll = idle + iowait;
        const uint64_t totalAll = user + nice + system + idleAll + irq + softirq + steal;
        if (label == "cpu") {
            totalSample = {totalAll, idleAll};
            gotTotal = true;
        } else {
            cores.push_back({totalAll, idleAll});
        }
    }

    if (!gotTotal)
        return;

    if (m_hasPrevCpu) {
        const uint64_t dt = totalSample.total - m_prevTotal.total;
        const uint64_t di = totalSample.idle - m_prevTotal.idle;
        if (dt > 0)
            m_snapshot.cpuPercent = std::clamp(100.0 * double(dt - di) / double(dt), 0.0, 100.0);

        m_snapshot.perCorePercent.resize(cores.size(), 0.0);
        for (size_t i = 0; i < cores.size() && i < m_prevCores.size(); ++i) {
            const uint64_t cdt = cores[i].total - m_prevCores[i].total;
            const uint64_t cdi = cores[i].idle - m_prevCores[i].idle;
            if (cdt > 0) {
                m_snapshot.perCorePercent[i] =
                        std::clamp(100.0 * double(cdt - cdi) / double(cdt), 0.0, 100.0);
            }
        }
    }
    m_prevTotal = totalSample;
    m_prevCores = std::move(cores);
    m_hasPrevCpu = true;
}

void SystemStatsMonitor::readMemory()
{
    std::ifstream file("/proc/meminfo");
    if (!file.is_open())
        return;

    uint64_t memTotal = 0, memAvailable = 0, swapTotal = 0, swapFree = 0;
    std::string key;
    uint64_t value = 0;
    std::string unit;
    while (file >> key >> value) {
        std::getline(file, unit);
        if (key == "MemTotal:")
            memTotal = value;
        else if (key == "MemAvailable:")
            memAvailable = value;
        else if (key == "SwapTotal:")
            swapTotal = value;
        else if (key == "SwapFree:")
            swapFree = value;
    }

    m_snapshot.ramTotalKb = memTotal;
    m_snapshot.ramUsedKb = memTotal >= memAvailable ? (memTotal - memAvailable) : 0;
    m_snapshot.ramPercent = memTotal > 0 ? (100.0 * double(m_snapshot.ramUsedKb) / double(memTotal)) : 0.0;
    m_snapshot.swapTotalKb = swapTotal;
    m_snapshot.swapUsedKb = swapTotal >= swapFree ? (swapTotal - swapFree) : 0;
}

void SystemStatsMonitor::readLoadAvg()
{
    std::ifstream file("/proc/loadavg");
    if (!file.is_open())
        return;
    file >> m_snapshot.load1 >> m_snapshot.load5 >> m_snapshot.load15;
}

void SystemStatsMonitor::readTemperature()
{
    double fallbackTemp = 0.0;
    bool hasFallback = false;
    std::error_code ec;

    for (const auto &entry : fs::directory_iterator("/sys/class/hwmon", ec)) {
        std::string name;
        readFirstLine(entry.path() / "name", name);
        const bool preferred = isPreferredSensor(name);
        for (const auto &file : fs::directory_iterator(entry.path(), ec)) {
            const std::string fname = file.path().filename().string();
            if (fname.rfind("temp", 0) != 0 || fname.find("_input") == std::string::npos)
                continue;
            double c = 0.0;
            if (!readMillidegrees(file.path(), c))
                continue;
            if (preferred) {
                m_snapshot.hasTemp = true;
                m_snapshot.tempCelsius = c;
                return;
            }
            if (!hasFallback) {
                fallbackTemp = c;
                hasFallback = true;
            }
        }
    }

    if (hasFallback) {
        m_snapshot.hasTemp = true;
        m_snapshot.tempCelsius = fallbackTemp;
        return;
    }

    for (const auto &entry : fs::directory_iterator("/sys/class/thermal", ec)) {
        const std::string fname = entry.path().filename().string();
        if (fname.rfind("thermal_zone", 0) != 0)
            continue;
        std::string type;
        readFirstLine(entry.path() / "type", type);
        double c = 0.0;
        if (!readMillidegrees(entry.path() / "temp", c))
            continue;
        if (isPreferredSensor(type)) {
            m_snapshot.hasTemp = true;
            m_snapshot.tempCelsius = c;
            return;
        }
        if (!hasFallback) {
            fallbackTemp = c;
            hasFallback = true;
        }
    }

    m_snapshot.hasTemp = hasFallback;
    m_snapshot.tempCelsius = hasFallback ? fallbackTemp : 0.0;
}

} // namespace bayu::shell
