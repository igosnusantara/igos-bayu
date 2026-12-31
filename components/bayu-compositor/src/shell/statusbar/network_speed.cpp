// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/network_speed.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace bayu::shell {

namespace {

uint64_t monotonicMs()
{
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

} // namespace

bool NetworkSpeedMonitor::isVirtualInterface(const std::string &name)
{
    return name.empty()
            || name == "lo"
            || name.rfind("veth", 0) == 0
            || name.rfind("docker", 0) == 0
            || name.rfind("podman", 0) == 0;
}

std::string NetworkSpeedMonitor::findDefaultInterface()
{
    std::ifstream route("/proc/net/route");
    if (!route.is_open())
        return {};
    std::string line;
    // Skip header line.
    std::getline(route, line);
    while (std::getline(route, line)) {
        std::istringstream iss(line);
        std::string iface;
        std::string destination;
        if (!(iss >> iface >> destination))
            continue;
        if (destination == "00000000" && !isVirtualInterface(iface))
            return iface;
    }
    return {};
}

bool NetworkSpeedMonitor::readInterfaceBytes(const std::string &iface, uint64_t &rx, uint64_t &tx)
{
    std::ifstream dev("/proc/net/dev");
    if (!dev.is_open())
        return false;
    std::string line;
    std::getline(dev, line);
    std::getline(dev, line);
    while (std::getline(dev, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        std::string name = line.substr(0, colon);
        name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return c == ' ' || c == '\t'; }),
                   name.end());
        if (name != iface)
            continue;
        std::istringstream iss(line.substr(colon + 1));
        uint64_t dummy = 0;
        if (!(iss >> rx >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> dummy >> tx))
            return false;
        return true;
    }
    return false;
}

std::string NetworkSpeedMonitor::readLocalIpv4(const std::string &iface)
{
    if (iface.empty())
        return {};
    ifaddrs *ifaddr = nullptr;
    if (getifaddrs(&ifaddr) != 0 || !ifaddr)
        return {};
    std::string ip;
    for (ifaddrs *ifa = ifaddr; ifa; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || !ifa->ifa_name || iface != ifa->ifa_name)
            continue;
        if (ifa->ifa_addr->sa_family == AF_INET) {
            char buf[INET_ADDRSTRLEN] = {};
            const auto *sin = reinterpret_cast<const sockaddr_in *>(ifa->ifa_addr);
            if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) {
                ip = buf;
                break;
            }
        }
    }
    freeifaddrs(ifaddr);
    return ip;
}

NetworkSpeedStats NetworkSpeedMonitor::sample()
{
    const uint64_t nowMs = monotonicMs();
    const std::string iface = findDefaultInterface();
    if (iface.empty()) {
        m_stats.interfaceName.clear();
        m_stats.localIp.clear();
        m_stats.online = false;
        m_stats.rxBytesPerSec = 0.0;
        m_stats.txBytesPerSec = 0.0;
        m_hasBaseline = false;
        m_lastInterface.clear();
        return m_stats;
    }

    uint64_t rx = 0;
    uint64_t tx = 0;
    if (!readInterfaceBytes(iface, rx, tx)) {
        m_stats.online = false;
        m_stats.rxBytesPerSec = 0.0;
        m_stats.txBytesPerSec = 0.0;
        return m_stats;
    }

    m_stats.interfaceName = iface;
    m_stats.localIp = readLocalIpv4(iface);
    m_stats.online = true;

    if (!m_hasBaseline || iface != m_lastInterface || nowMs <= m_lastSampleMs || rx < m_lastRxBytes
        || tx < m_lastTxBytes) {
        m_lastInterface = iface;
        m_lastRxBytes = rx;
        m_lastTxBytes = tx;
        m_lastSampleMs = nowMs;
        m_hasBaseline = true;
        m_stats.rxBytesPerSec = 0.0;
        m_stats.txBytesPerSec = 0.0;
        return m_stats;
    }

    const uint64_t dRx = rx - m_lastRxBytes;
    const uint64_t dTx = tx - m_lastTxBytes;
    const double seconds = static_cast<double>(nowMs - m_lastSampleMs) / 1000.0;

    m_lastRxBytes = rx;
    m_lastTxBytes = tx;
    m_lastSampleMs = nowMs;

    m_stats.rxBytesPerSec = seconds > 0.0 ? static_cast<double>(dRx) / seconds : 0.0;
    m_stats.txBytesPerSec = seconds > 0.0 ? static_cast<double>(dTx) / seconds : 0.0;
    m_stats.totalRxBytes += dRx;
    m_stats.totalTxBytes += dTx;
    m_stats.peakRxBytesPerSec = std::max(m_stats.peakRxBytesPerSec, m_stats.rxBytesPerSec);
    m_stats.peakTxBytesPerSec = std::max(m_stats.peakTxBytesPerSec, m_stats.txBytesPerSec);
    m_stats.rxHistory.push_back(m_stats.rxBytesPerSec);
    m_stats.txHistory.push_back(m_stats.txBytesPerSec);
    if (m_stats.rxHistory.size() > 60)
        m_stats.rxHistory.erase(m_stats.rxHistory.begin());
    if (m_stats.txHistory.size() > 60)
        m_stats.txHistory.erase(m_stats.txHistory.begin());
    return m_stats;
}

void NetworkSpeedMonitor::resetSession()
{
    // Preserve current byte/time baseline so live KB/s rates stay uninterrupted.
    m_stats.totalRxBytes = 0;
    m_stats.totalTxBytes = 0;
    m_stats.peakRxBytesPerSec = 0.0;
    m_stats.peakTxBytesPerSec = 0.0;
}

std::string NetworkSpeedMonitor::formatRate(double bytesPerSec)
{
    char buf[32] = {};
    if (bytesPerSec < 1024.0)
        std::snprintf(buf, sizeof(buf), "%.0f B/s", std::max(0.0, bytesPerSec));
    else if (bytesPerSec < 1024.0 * 1024.0)
        std::snprintf(buf, sizeof(buf), "%.0f KB/s", bytesPerSec / 1024.0);
    else
        std::snprintf(buf, sizeof(buf), "%.1f MB/s", bytesPerSec / (1024.0 * 1024.0));
    return buf;
}

std::string NetworkSpeedMonitor::formatBytes(uint64_t bytes)
{
    char buf[32] = {};
    const double b = static_cast<double>(bytes);
    if (b < 1024.0)
        std::snprintf(buf, sizeof(buf), "%.0f B", b);
    else if (b < 1024.0 * 1024.0)
        std::snprintf(buf, sizeof(buf), "%.1f KB", b / 1024.0);
    else if (b < 1024.0 * 1024.0 * 1024.0)
        std::snprintf(buf, sizeof(buf), "%.2f MB", b / (1024.0 * 1024.0));
    else
        std::snprintf(buf, sizeof(buf), "%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
    return buf;
}

} // namespace bayu::shell
