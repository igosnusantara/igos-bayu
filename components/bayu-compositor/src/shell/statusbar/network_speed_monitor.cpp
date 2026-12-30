// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/network_speed_monitor.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace bayu::shell {

NetworkSpeedMonitor::NetworkSpeedMonitor(int intervalMs)
    : m_intervalMs(std::clamp(intervalMs, 500, 60000))
{
    m_timer.onTimeout = [this] {
        if (!m_paused)
            sample();
    };
}

void NetworkSpeedMonitor::setIntervalMs(int intervalMs)
{
    m_intervalMs = std::clamp(intervalMs, 500, 60000);
    if (!m_paused)
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void NetworkSpeedMonitor::setPaused(bool paused)
{
    m_paused = paused;
    if (paused)
        m_timer.stop();
    else
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void NetworkSpeedMonitor::start()
{
    sample();
    if (!m_paused)
        m_timer.start(std::chrono::milliseconds(m_intervalMs));
}

void NetworkSpeedMonitor::stop()
{
    m_timer.stop();
}

bool NetworkSpeedMonitor::isVirtualInterface(const std::string &name)
{
    return name == "lo" || name.rfind("veth", 0) == 0 || name.rfind("docker", 0) == 0
            || name.rfind("podman", 0) == 0;
}

std::string NetworkSpeedMonitor::defaultRouteInterface()
{
    std::ifstream file("/proc/net/route");
    if (!file.is_open())
        return {};
    std::string line;
    std::getline(file, line); // header
    while (std::getline(file, line)) {
        std::istringstream ss(line);
        std::string iface, dest;
        if (!(ss >> iface >> dest))
            continue;
        if (dest == "00000000" && !isVirtualInterface(iface))
            return iface;
    }
    return {};
}

bool NetworkSpeedMonitor::readInterfaceBytes(const std::string &iface, uint64_t &rx, uint64_t &tx)
{
    std::ifstream file("/proc/net/dev");
    if (!file.is_open())
        return false;
    std::string line;
    std::getline(file, line); // header 1
    std::getline(file, line); // header 2
    while (std::getline(file, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        std::istringstream nameStream(line.substr(0, colon));
        std::string name;
        nameStream >> name;
        if (name != iface)
            continue;
        std::istringstream stats(line.substr(colon + 1));
        uint64_t dummy = 0;
        stats >> rx >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> tx;
        return true;
    }
    return false;
}

void NetworkSpeedMonitor::sample()
{
    const auto now = std::chrono::steady_clock::now();
    const std::string iface = defaultRouteInterface();
    if (iface.empty()) {
        m_snapshot.interfaceName.clear();
        m_snapshot.connected = false;
        m_snapshot.rxBytesPerSec = 0.0;
        m_snapshot.txBytesPerSec = 0.0;
        m_hasPrev = false;
        m_lastIface.clear();
        updated();
        return;
    }

    uint64_t rx = 0, tx = 0;
    if (!readInterfaceBytes(iface, rx, tx))
        return;

    m_snapshot.interfaceName = iface;
    m_snapshot.connected = true;

    if (m_hasPrev && iface == m_lastIface) {
        const double seconds = std::chrono::duration<double>(now - m_prevTime).count();
        if (seconds > 0.0) {
            const uint64_t dRx = rx >= m_prevRx ? (rx - m_prevRx) : 0;
            const uint64_t dTx = tx >= m_prevTx ? (tx - m_prevTx) : 0;
            m_snapshot.rxBytesPerSec = double(dRx) / seconds;
            m_snapshot.txBytesPerSec = double(dTx) / seconds;
            m_snapshot.rxSessionBytes += dRx;
            m_snapshot.txSessionBytes += dTx;
            m_snapshot.rxPeakBytesPerSec =
                    std::max(m_snapshot.rxPeakBytesPerSec, m_snapshot.rxBytesPerSec);
            m_snapshot.txPeakBytesPerSec =
                    std::max(m_snapshot.txPeakBytesPerSec, m_snapshot.txBytesPerSec);
        }
    }

    m_lastIface = iface;
    m_prevRx = rx;
    m_prevTx = tx;
    m_prevTime = now;
    m_hasPrev = true;
    updated();
}

std::string NetworkSpeedMonitor::formatRate(double bytesPerSec)
{
    char buf[32];
    if (bytesPerSec >= 1024.0 * 1024.0)
        std::snprintf(buf, sizeof(buf), "%.1f MB/s", bytesPerSec / (1024.0 * 1024.0));
    else if (bytesPerSec >= 1024.0)
        std::snprintf(buf, sizeof(buf), "%.0f KB/s", bytesPerSec / 1024.0);
    else
        std::snprintf(buf, sizeof(buf), "%.0f B/s", bytesPerSec);
    return buf;
}

} // namespace bayu::shell
