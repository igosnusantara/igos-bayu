// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "base/signal.h"
#include "base/timer.h"

namespace bayu::shell {

struct SystemStatsSnapshot {
    double cpuPercent = 0.0;
    std::vector<double> perCorePercent;
    double ramPercent = 0.0;
    uint64_t ramUsedKb = 0;
    uint64_t ramTotalKb = 0;
    uint64_t swapUsedKb = 0;
    uint64_t swapTotalKb = 0;
    bool hasTemp = false;
    double tempCelsius = 0.0;
    double load1 = 0.0;
    double load5 = 0.0;
    double load15 = 0.0;
};

// Polls /proc/stat, /proc/meminfo, /proc/loadavg, and hwmon/thermal_zone.
// Safe in VMs: missing temperature sensors hide the temp field cleanly.
class SystemStatsMonitor
{
public:
    explicit SystemStatsMonitor(int intervalMs = 2000, bool showTemp = true);

    void setIntervalMs(int intervalMs);
    void setShowTemp(bool showTemp);
    void setPaused(bool paused);
    void start();
    void stop();
    void sample();

    const SystemStatsSnapshot &snapshot() const { return m_snapshot; }
    base::Signal<> updated;

private:
    struct CpuSample {
        uint64_t total = 0;
        uint64_t idle = 0;
    };

    void readCpu();
    void readMemory();
    void readLoadAvg();
    void readTemperature();

    base::Timer m_timer;
    int m_intervalMs = 2000;
    bool m_showTemp = true;
    bool m_paused = false;
    bool m_hasPrevCpu = false;
    CpuSample m_prevTotal;
    std::vector<CpuSample> m_prevCores;
    SystemStatsSnapshot m_snapshot;
};

} // namespace bayu::shell
