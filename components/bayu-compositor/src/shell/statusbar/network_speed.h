// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_NETWORK_SPEED_H_
#define BAYU_SHELL_STATUSBAR_NETWORK_SPEED_H_

#include <cstdint>
#include <string>
#include <vector>

namespace bayu::shell {

struct NetworkSpeedStats
{
    std::string interfaceName;
    std::string localIp;
    bool online = false;

    double rxBytesPerSec = 0.0;
    double txBytesPerSec = 0.0;
    uint64_t totalRxBytes = 0;
    uint64_t totalTxBytes = 0;
    double peakRxBytesPerSec = 0.0;
    double peakTxBytesPerSec = 0.0;
    std::vector<double> rxHistory; // last 60 samples (B/s)
    std::vector<double> txHistory; // last 60 samples (B/s)
};

// Lightweight /proc/net/{route,dev} sampler for the panel Network Speed applet.
// Ignores virtual interfaces (lo, veth*, docker*, podman*) and fails softly
// to 0 B/s when offline or inside a VM with no active NIC.
class NetworkSpeedMonitor
{
public:
    NetworkSpeedStats sample();
    const NetworkSpeedStats &last() const { return m_stats; }
    void resetSession();

    static std::string formatRate(double bytesPerSec);
    static std::string formatBytes(uint64_t bytes);
    static bool isVirtualInterface(const std::string &name);

private:
    static std::string findDefaultInterface();
    static bool readInterfaceBytes(const std::string &iface, uint64_t &rx, uint64_t &tx);
    static std::string readLocalIpv4(const std::string &iface);

    std::string m_lastInterface;
    uint64_t m_lastRxBytes = 0;
    uint64_t m_lastTxBytes = 0;
    uint64_t m_lastSampleMs = 0;
    bool m_hasBaseline = false;
    NetworkSpeedStats m_stats;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_NETWORK_SPEED_H_
