// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_
#define BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_

#include <cstdint>
#include <optional>
#include <string>

namespace bayu::shell {

struct SystemStatsSnapshot
{
    double cpuPercent = 0.0;
    double ramPercent = 0.0;
    uint64_t ramTotalKb = 0;
    uint64_t ramAvailableKb = 0;
    std::optional<double> tempCelsius;
};

// Lightweight /proc/stat, /proc/meminfo, and thermal_zone sampler.
// Safely omits temperature in VMs without physical thermal sensors.
class SystemStatsMonitor
{
public:
    SystemStatsSnapshot sample();
    const SystemStatsSnapshot &last() const { return m_stats; }
    std::string formatPanelText(bool showTemp) const;

private:
    double sampleCpu();
    void sampleMemory();
    std::optional<double> sampleTemp() const;

    uint64_t m_prevTotal = 0;
    uint64_t m_prevIdle = 0;
    bool m_hasCpuBaseline = false;
    SystemStatsSnapshot m_stats;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_SYSTEM_STATS_H_
