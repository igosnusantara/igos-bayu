// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_
#define BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bayu::shell {

struct TopProcess
{
    int pid = 0;
    std::string name;
    double cpuPercent = 0.0;
};

struct SystemStatsSnapshot
{
    // CPU
    double cpuPercent = 0.0;
    double cpuUserPercent = 0.0;
    double cpuNicePercent = 0.0;
    double cpuSystemPercent = 0.0;
    std::vector<double> cpuHistory; // last 30 samples (0..100)
    std::optional<double> tempCelsius;
    std::vector<TopProcess> topProcesses;

    // Memory (kB)
    double ramPercent = 0.0;
    uint64_t ramTotalKb = 0;
    uint64_t ramAvailableKb = 0;
    uint64_t ramCachedKb = 0;
    uint64_t ramBuffersKb = 0;
    uint64_t swapTotalKb = 0;
    uint64_t swapFreeKb = 0;

    // Network (excluding lo)
    double netRxRateBps = 0.0;
    double netTxRateBps = 0.0;
    uint64_t netRxSessionBytes = 0;
    uint64_t netTxSessionBytes = 0;

    // Battery (only if present)
    bool hasBattery = false;
    int batteryPercent = 0;
    std::string batteryStatus;
    std::string batteryHealth;
    int batteryCycleCount = -1;

    // Disk (/)
    uint64_t diskTotalBytes = 0;
    uint64_t diskFreeBytes = 0;
    std::string diskDeviceLabel;

    // GPU
    std::string gpuName;
    std::optional<double> gpuPercent;
};

// Lightweight /proc and /sys sampler for panel text and detail popover.
class SystemStatsMonitor
{
public:
    SystemStatsSnapshot sample();
    // Samples heavier detail fields (top processes, battery, disk, GPU) when popover is open.
    SystemStatsSnapshot sampleDetailed();
    const SystemStatsSnapshot &last() const { return m_stats; }
    std::string formatPanelText(bool showTemp) const;

    // Resets session network counters (Sent/Received/Total) to 0 without affecting live rates.
    void resetNetworkBaseline();

    static std::string formatBytes(uint64_t bytes);
    static std::string formatRate(double bytesPerSec);

private:
    void sampleCpu();
    void sampleMemory();
    void sampleNetwork();
    void sampleTopProcesses();
    void sampleBattery();
    void sampleDisk();
    void sampleGpu();
    std::optional<double> sampleTemp() const;

    // CPU baseline
    uint64_t m_prevTotal = 0;
    uint64_t m_prevIdle = 0;
    uint64_t m_prevUser = 0;
    uint64_t m_prevNice = 0;
    uint64_t m_prevSystem = 0;
    bool m_hasCpuBaseline = false;

    // Network baseline
    uint64_t m_prevNetRx = 0;
    uint64_t m_prevNetTx = 0;
    uint64_t m_baseNetRx = 0;
    uint64_t m_baseNetTx = 0;
    double m_prevNetTime = 0.0;
    bool m_hasNetBaseline = false;

    SystemStatsSnapshot m_stats;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_
