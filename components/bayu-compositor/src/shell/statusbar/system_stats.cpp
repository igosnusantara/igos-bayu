// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/system_stats.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/statvfs.h>

namespace bayu::shell {

namespace {

constexpr size_t kHistorySize = 30;

bool isPreferredThermalType(const std::string &type)
{
    return type == "x86_pkg_temp" || type == "k10temp" || type == "coretemp";
}

double monotonicSeconds()
{
    timespec ts {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return double(ts.tv_sec) + double(ts.tv_nsec) * 1e-9;
}

bool readNetTotals(uint64_t &rxOut, uint64_t &txOut)
{
    std::ifstream file("/proc/net/dev");
    if (!file.is_open())
        return false;
    rxOut = 0;
    txOut = 0;
    std::string line;
    int lineIdx = 0;
    while (std::getline(file, line)) {
        if (++lineIdx <= 2)
            continue;
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        std::string iface = line.substr(0, colon);
        iface.erase(0, iface.find_first_not_of(" \t"));
        if (iface == "lo")
            continue;
        std::istringstream iss(line.substr(colon + 1));
        uint64_t rxBytes = 0, dummy = 0, txBytes = 0;
        if (!(iss >> rxBytes >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> txBytes))
            continue;
        rxOut += rxBytes;
        txOut += txBytes;
    }
    return true;
}

std::string readTrimmedFile(const std::filesystem::path &path)
{
    std::ifstream f(path);
    std::string s;
    if (std::getline(f, s)) {
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
            s.pop_back();
    }
    return s;
}

struct BlockDeviceInfo {
    std::string model;
    bool ssd = false;
    bool knownType = false;
};

void collectBlockDevices(const std::filesystem::path &devicePath, std::set<std::string> &visited,
                         std::vector<BlockDeviceInfo> &devices)
{
    std::error_code error;
    const auto path = std::filesystem::canonical(devicePath, error);
    if (error || !visited.insert(path.string()).second)
        return;

    // A mounted partition inherits the characteristics and model of its disk.
    std::error_code partitionError;
    if (std::filesystem::exists(path / "partition", partitionError)) {
        collectBlockDevices(path.parent_path(), visited, devices);
        return;
    }

    const auto slaves = path / "slaves";
    bool hasSlaves = false;
    for (std::filesystem::directory_iterator it(slaves, error), end; !error && it != end; it.increment(error)) {
        hasSlaves = true;
        collectBlockDevices(it->path(), visited, devices);
    }
    if (hasSlaves)
        return;

    const std::string deviceName = path.filename().string();
    BlockDeviceInfo info;
    info.model = readTrimmedFile(path / "device/model");
    if (info.model.empty())
        info.model = deviceName;
    const std::string rotational = readTrimmedFile(path / "queue/rotational");
    if (rotational == "0" || rotational == "1" || deviceName.rfind("nvme", 0) == 0) {
        info.knownType = true;
        info.ssd = rotational == "0" || deviceName.rfind("nvme", 0) == 0;
    }
    devices.push_back(std::move(info));
}

std::string rootDeviceLabel()
{
    struct stat root {};
    if (stat("/", &root) != 0)
        return {};
    const auto path = std::filesystem::path("/sys/dev/block")
            / (std::to_string(major(root.st_dev)) + ":" + std::to_string(minor(root.st_dev)));
    std::set<std::string> visited;
    std::vector<BlockDeviceInfo> devices;
    collectBlockDevices(path, visited, devices);
    if (devices.empty())
        return {};

    const bool allKnown = std::all_of(devices.begin(), devices.end(), [](const auto &d) { return d.knownType; });
    const bool allSsd = allKnown && std::all_of(devices.begin(), devices.end(), [](const auto &d) { return d.ssd; });
    const bool allHdd = allKnown && std::none_of(devices.begin(), devices.end(), [](const auto &d) { return d.ssd; });
    std::string label = allSsd ? "SSD" : allHdd ? "HDD" : allKnown ? "Mixed storage" : "Storage";
    if (devices.size() == 1 && !devices.front().model.empty())
        label += " · " + devices.front().model;
    else if (devices.size() > 1)
        label += " · " + std::to_string(devices.size()) + " devices";
    return label;
}

} // namespace

void SystemStatsMonitor::sampleCpu()
{
    std::ifstream stat("/proc/stat");
    if (!stat.is_open())
        return;
    std::string line;
    if (!std::getline(stat, line))
        return;
    std::istringstream iss(line);
    std::string label;
    uint64_t user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (!(iss >> label >> user >> nice >> system >> idle) || label != "cpu")
        return;
    iss >> iowait >> irq >> softirq >> steal;

    const uint64_t totalIdle = idle + iowait;
    const uint64_t total = user + nice + system + totalIdle + irq + softirq + steal;
    if (!m_hasCpuBaseline) {
        m_prevTotal = total;
        m_prevIdle = totalIdle;
        m_prevUser = user;
        m_prevNice = nice;
        m_prevSystem = system;
        m_hasCpuBaseline = true;
        return;
    }

    if (total <= m_prevTotal)
        return;

    const uint64_t dTotal = total - m_prevTotal;
    const uint64_t dIdle = totalIdle >= m_prevIdle ? totalIdle - m_prevIdle : 0;
    const uint64_t dUser = user >= m_prevUser ? user - m_prevUser : 0;
    const uint64_t dNice = nice >= m_prevNice ? nice - m_prevNice : 0;
    const uint64_t dSystem = system >= m_prevSystem ? system - m_prevSystem : 0;

    m_prevTotal = total;
    m_prevIdle = totalIdle;
    m_prevUser = user;
    m_prevNice = nice;
    m_prevSystem = system;

    const double inv = 100.0 / double(dTotal);
    m_stats.cpuPercent = std::clamp(double(dTotal - dIdle) * inv, 0.0, 100.0);
    m_stats.cpuUserPercent = std::clamp(double(dUser) * inv, 0.0, 100.0);
    m_stats.cpuNicePercent = std::clamp(double(dNice) * inv, 0.0, 100.0);
    m_stats.cpuSystemPercent = std::clamp(double(dSystem) * inv, 0.0, 100.0);

    m_stats.cpuHistory.push_back(m_stats.cpuPercent);
    if (m_stats.cpuHistory.size() > kHistorySize)
        m_stats.cpuHistory.erase(m_stats.cpuHistory.begin());
}

void SystemStatsMonitor::sampleMemory()
{
    std::ifstream mem("/proc/meminfo");
    if (!mem.is_open())
        return;
    std::string key;
    uint64_t value = 0;
    std::string unit;
    uint64_t total = 0, available = 0, cached = 0, buffers = 0, swapTotal = 0, swapFree = 0;
    while (mem >> key >> value) {
        std::getline(mem, unit); // discard rest of line
        if (key == "MemTotal:")
            total = value;
        else if (key == "MemAvailable:")
            available = value;
        else if (key == "Cached:")
            cached = value;
        else if (key == "Buffers:")
            buffers = value;
        else if (key == "SwapTotal:")
            swapTotal = value;
        else if (key == "SwapFree:")
            swapFree = value;
    }
    m_stats.ramTotalKb = total;
    m_stats.ramAvailableKb = available;
    m_stats.ramCachedKb = cached;
    m_stats.ramBuffersKb = buffers;
    m_stats.swapTotalKb = swapTotal;
    m_stats.swapFreeKb = swapFree;
    m_stats.ramPercent = total > 0 ? std::clamp(100.0 * double(total - available) / double(total), 0.0, 100.0) : 0.0;
}

void SystemStatsMonitor::sampleNetwork()
{
    uint64_t rx = 0, tx = 0;
    if (!readNetTotals(rx, tx))
        return;
    const double now = monotonicSeconds();
    if (!m_hasNetBaseline) {
        m_prevNetRx = rx;
        m_prevNetTx = tx;
        m_baseNetRx = rx;
        m_baseNetTx = tx;
        m_prevNetTime = now;
        m_hasNetBaseline = true;
        return;
    }
    const double dt = now - m_prevNetTime;
    if (dt >= 0.2) {
        m_stats.netRxRateBps = rx >= m_prevNetRx ? double(rx - m_prevNetRx) / dt : 0.0;
        m_stats.netTxRateBps = tx >= m_prevNetTx ? double(tx - m_prevNetTx) / dt : 0.0;
        m_prevNetRx = rx;
        m_prevNetTx = tx;
        m_prevNetTime = now;
    }
    m_stats.netRxSessionBytes = rx >= m_baseNetRx ? rx - m_baseNetRx : 0;
    m_stats.netTxSessionBytes = tx >= m_baseNetTx ? tx - m_baseNetTx : 0;
}

void SystemStatsMonitor::resetNetworkBaseline()
{
    uint64_t rx = 0, tx = 0;
    if (readNetTotals(rx, tx)) {
        m_baseNetRx = rx;
        m_baseNetTx = tx;
        m_stats.netRxSessionBytes = 0;
        m_stats.netTxSessionBytes = 0;
    }
}

void SystemStatsMonitor::sampleTopProcesses()
{
    std::vector<TopProcess> procs;
    std::error_code ec;
    const double uptime = [&] {
        std::ifstream f("/proc/uptime");
        double u = 0.0;
        f >> u;
        return u;
    }();
    if (uptime <= 0.0)
        return;

    for (const auto &entry : std::filesystem::directory_iterator("/proc", ec)) {
        if (!entry.is_directory(ec))
            continue;
        const std::string pidStr = entry.path().filename().string();
        if (pidStr.empty() || !std::all_of(pidStr.begin(), pidStr.end(), [](unsigned char c) { return std::isdigit(c); }))
            continue;
        std::ifstream sf(entry.path() / "stat");
        std::string line;
        if (!std::getline(sf, line))
            continue;
        const size_t openP = line.find('(');
        const size_t closeP = line.rfind(')');
        if (openP == std::string::npos || closeP == std::string::npos || closeP <= openP)
            continue;
        std::string comm = line.substr(openP + 1, closeP - openP - 1);
        std::istringstream iss(line.substr(closeP + 2));
        std::string state;
        uint64_t dummy = 0, utime = 0, stime = 0;
        iss >> state;
        for (int i = 0; i < 10; ++i)
            iss >> dummy;
        if (!(iss >> utime >> stime))
            continue;
        const double totalSec = double(utime + stime) / 100.0;
        const double pct = std::clamp(100.0 * totalSec / uptime, 0.0, 100.0);
        if (pct > 0.0) {
            TopProcess tp;
            tp.pid = std::stoi(pidStr);
            tp.name = std::move(comm);
            tp.cpuPercent = pct;
            procs.push_back(std::move(tp));
        }
    }
    std::sort(procs.begin(), procs.end(), [](const TopProcess &a, const TopProcess &b) {
        return a.cpuPercent > b.cpuPercent;
    });
    if (procs.size() > 5)
        procs.resize(5);
    m_stats.topProcesses = std::move(procs);
}

void SystemStatsMonitor::sampleBattery()
{
    m_stats.hasBattery = false;
    std::error_code ec;
    const std::filesystem::path base("/sys/class/power_supply");
    if (!std::filesystem::exists(base, ec))
        return;
    for (const auto &entry : std::filesystem::directory_iterator(base, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("BAT", 0) != 0)
            continue;
        const std::string cap = readTrimmedFile(entry.path() / "capacity");
        if (cap.empty())
            continue;
        m_stats.hasBattery = true;
        m_stats.batteryPercent = std::clamp(std::atoi(cap.c_str()), 0, 100);
        m_stats.batteryStatus = readTrimmedFile(entry.path() / "status");
        const std::string full = readTrimmedFile(entry.path() / "energy_full");
        const std::string design = readTrimmedFile(entry.path() / "energy_full_design");
        if (!full.empty() && !design.empty()) {
            const double f = std::atof(full.c_str());
            const double d = std::atof(design.c_str());
            if (d > 0.0) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.0f%%", std::clamp(100.0 * f / d, 0.0, 100.0));
                m_stats.batteryHealth = buf;
            }
        }
        const std::string cycles = readTrimmedFile(entry.path() / "cycle_count");
        m_stats.batteryCycleCount = cycles.empty() ? -1 : std::atoi(cycles.c_str());
        return;
    }
}

void SystemStatsMonitor::sampleDisk()
{
    struct statvfs st {};
    if (statvfs("/", &st) == 0) {
        m_stats.diskTotalBytes = uint64_t(st.f_blocks) * uint64_t(st.f_frsize);
        m_stats.diskFreeBytes = uint64_t(st.f_bavail) * uint64_t(st.f_frsize);
    }
    m_stats.diskDeviceLabel = rootDeviceLabel();
}

void SystemStatsMonitor::sampleGpu()
{
    m_stats.gpuPercent.reset();
    m_stats.gpuName = "GPU";
    std::error_code ec;
    const std::filesystem::path drm("/sys/class/drm");
    if (!std::filesystem::exists(drm, ec))
        return;
    for (const auto &entry : std::filesystem::directory_iterator(drm, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("card", 0) != 0 || name.find('-') != std::string::npos)
            continue;

        const std::filesystem::path devicePath = entry.path() / "device";
        const std::string productName = readTrimmedFile(devicePath / "product_name");
        const std::string vendor = readTrimmedFile(devicePath / "vendor");
        const std::filesystem::path driverLink = devicePath / "driver";
        const std::filesystem::path driverPath = std::filesystem::read_symlink(driverLink, ec);
        ec.clear();

        std::string gpuName = productName;
        if (gpuName.empty()) {
            if (vendor == "0x8086" || driverPath.filename() == "i915" || driverPath.filename() == "xe")
                gpuName = "Intel Graphics";
            else if (vendor == "0x1002" || driverPath.filename() == "amdgpu")
                gpuName = "AMD Radeon Graphics";
            else if (vendor == "0x10de" || driverPath.filename() == "nvidia")
                gpuName = "NVIDIA Graphics";
            else
                gpuName = "GPU (" + name + ")";
        }

        const std::filesystem::path busyPath = devicePath / "gpu_busy_percent";
        const std::string val = readTrimmedFile(busyPath);
        if (!val.empty()) {
            m_stats.gpuName = std::move(gpuName);
            m_stats.gpuPercent = std::clamp(std::atof(val.c_str()), 0.0, 100.0);
            return;
        }

        // Keep a useful vendor/model label even when the kernel driver does
        // not expose utilization through gpu_busy_percent.
        if (m_stats.gpuName == "GPU")
            m_stats.gpuName = std::move(gpuName);
    }
}

std::optional<double> SystemStatsMonitor::sampleTemp() const
{
    std::error_code ec;
    const std::filesystem::path base("/sys/class/thermal");
    if (std::filesystem::exists(base, ec)) {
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
        if (fallback)
            return fallback;
    }

    const std::filesystem::path hwmon("/sys/class/hwmon");
    if (std::filesystem::exists(hwmon, ec)) {
        for (const auto &entry : std::filesystem::directory_iterator(hwmon, ec)) {
            const std::filesystem::path t = entry.path() / "temp1_input";
            if (!std::filesystem::exists(t, ec))
                continue;
            std::ifstream tf(t);
            double milliC = 0.0;
            if (tf >> milliC && milliC > 0.0)
                return milliC / 1000.0;
        }
    }
    return std::nullopt;
}

SystemStatsSnapshot SystemStatsMonitor::sample()
{
    sampleCpu();
    sampleMemory();
    sampleNetwork();
    m_stats.tempCelsius = sampleTemp();
    return m_stats;
}

SystemStatsSnapshot SystemStatsMonitor::sampleDetailed()
{
    sample();
    sampleTopProcesses();
    sampleBattery();
    sampleDisk();
    sampleGpu();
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

std::string SystemStatsMonitor::formatBytes(uint64_t bytes)
{
    char buf[32];
    if (bytes >= uint64_t(1024) * 1024 * 1024)
        std::snprintf(buf, sizeof(buf), "%.2f GB", double(bytes) / (1024.0 * 1024.0 * 1024.0));
    else if (bytes >= 1024 * 1024)
        std::snprintf(buf, sizeof(buf), "%.1f MB", double(bytes) / (1024.0 * 1024.0));
    else if (bytes >= 1024)
        std::snprintf(buf, sizeof(buf), "%.0f KB", double(bytes) / 1024.0);
    else
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    return buf;
}

std::string SystemStatsMonitor::formatRate(double bytesPerSec)
{
    char buf[32];
    if (bytesPerSec >= 1024.0 * 1024.0)
        std::snprintf(buf, sizeof(buf), "%.1f MB/s", bytesPerSec / (1024.0 * 1024.0));
    else
        std::snprintf(buf, sizeof(buf), "%.0f KB/s", bytesPerSec / 1024.0);
    return buf;
}

} // namespace bayu::shell
