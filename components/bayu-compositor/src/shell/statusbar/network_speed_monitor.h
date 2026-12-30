// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "base/signal.h"
#include "base/timer.h"

namespace bayu::shell {

struct NetworkSpeedSnapshot {
    std::string interfaceName;
    bool connected = false;
    double rxBytesPerSec = 0.0;
    double txBytesPerSec = 0.0;
    uint64_t rxSessionBytes = 0;
    uint64_t txSessionBytes = 0;
    double rxPeakBytesPerSec = 0.0;
    double txPeakBytesPerSec = 0.0;
};

// Reads default-route interface from /proc/net/route and byte deltas from
// /proc/net/dev, ignoring lo, veth*, docker*, and podman*.
class NetworkSpeedMonitor
{
public:
    explicit NetworkSpeedMonitor(int intervalMs = 1000);

    void setIntervalMs(int intervalMs);
    void setPaused(bool paused);
    void start();
    void stop();
    void sample();

    const NetworkSpeedSnapshot &snapshot() const { return m_snapshot; }
    static std::string formatRate(double bytesPerSec);

    base::Signal<> updated;

private:
    static bool isVirtualInterface(const std::string &name);
    static std::string defaultRouteInterface();
    static bool readInterfaceBytes(const std::string &iface, uint64_t &rx, uint64_t &tx);

    base::Timer m_timer;
    int m_intervalMs = 1000;
    bool m_paused = false;
    bool m_hasPrev = false;
    std::string m_lastIface;
    uint64_t m_prevRx = 0;
    uint64_t m_prevTx = 0;
    std::chrono::steady_clock::time_point m_prevTime;
    NetworkSpeedSnapshot m_snapshot;
};

} // namespace bayu::shell
