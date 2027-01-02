// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/wireless_status.h"

#include <cctype>
#include <cstdlib>

#include "base/dbus.h"
#include "bayu/networkmanager/client.h"
#include "bayu/networkmanager/handler.h"
#include "bayu/networkmanager/wifi_utils.h"
#include "core/main_loop.h"

namespace bayu::shell {

namespace dbus = base::dbus;
namespace nm = networkmanager;

static std::string countryFromRegulatory(const std::string &output)
{
    const size_t country = output.find("country ");
    if (country == std::string::npos)
        return {};
    const size_t pos = country + 8;
    if (pos + 2 > output.size() || !std::isupper(static_cast<unsigned char>(output[pos]))
        || !std::isupper(static_cast<unsigned char>(output[pos + 1])))
        return {};
    const std::string code = output.substr(pos, 2);
    return code == "00" ? std::string() : code;
}

static std::string countryFromAssociatedScan(const std::string &output)
{
    bool associated = false;
    size_t start = 0;
    while (start < output.size()) {
        const size_t end = output.find('\n', start);
        const std::string line = output.substr(start, end == std::string::npos ? end : end - start);
        if (line.rfind("BSS ", 0) == 0)
            associated = line.find("(associated)") != std::string::npos;
        if (associated) {
            const size_t country = line.find("Country:");
            if (country != std::string::npos) {
                size_t code = country + 8;
                while (code < line.size() && std::isspace(static_cast<unsigned char>(line[code])))
                    ++code;
                if (code + 2 <= line.size() && std::isupper(static_cast<unsigned char>(line[code]))
                    && std::isupper(static_cast<unsigned char>(line[code + 1]))) {
                    const std::string value = line.substr(code, 2);
                    if (value != "00")
                        return value;
                }
            }
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return {};
}

static std::string standardFromLink(const std::string &output)
{
    if (output.find("EHT-MCS") != std::string::npos || output.find("EHT-NSS") != std::string::npos)
        return "Wi-Fi 7";
    if (output.find("HE-MCS") != std::string::npos || output.find("HE-NSS") != std::string::npos) {
        const size_t marker = output.find("freq:");
        if (marker != std::string::npos) {
            const unsigned frequency = unsigned(std::strtoul(output.c_str() + marker + 5, nullptr, 10));
            if (frequency >= 5925)
                return "Wi-Fi 6E";
        }
        return "Wi-Fi 6";
    }
    if (output.find("VHT-MCS") != std::string::npos || output.find("VHT-NSS") != std::string::npos)
        return "Wi-Fi 5";
    if (output.find("HT-MCS") != std::string::npos || output.find("HT-NSS") != std::string::npos)
        return "Wi-Fi 4";
    return {};
}

WirelessStatus::WirelessStatus()
    : m_client(nm::Client::instance())
    , m_handler(std::make_unique<nm::Handler>())
{
    m_subscriptions.push_back(m_client->changed.connect([this] {
        updateActiveConnection();
        changed();
    }));
    m_subscriptions.push_back(m_client->readyChanged.connect([this] {
        updateActiveConnection();
        changed();
    }));
    m_subscriptions.push_back(m_handler->hotspotActiveChanged.connect([this] { changed(); }));
    updateActiveConnection();
}

WirelessStatus::~WirelessStatus()
{
    m_subscriptions.clear();
}

bool WirelessStatus::ready() const
{
    return m_client->ready();
}

StatusBarIndicators::Network WirelessStatus::network() const
{
    StatusBarIndicators::Network network;
    network.wirelessHwEnabled = ready() && m_client->manager("WirelessHardwareEnabled").value<bool>(false);
    network.wirelessEnabled = ready() && m_client->manager("WirelessEnabled").value<bool>(false);
    network.hotspotActive = m_handler->hotspotActive();
    network.wirelessName = m_wirelessName;
    network.wirelessStandard = m_wirelessStandard;
    network.wirelessCountryCode = m_wirelessCountryCode;
    network.wirelessIcon = m_wirelessIcon;
    network.wiredHwEnabled = m_wiredHwEnabled;
    network.wiredConnected = m_wiredConnected;
    network.wiredPrimary = m_wiredPrimary;
    network.wiredName = m_wiredName;
    network.wiredIcon = m_wiredConnected ? "network-wired"
            : m_wiredHwEnabled        ? "network-wired-unavailable"
                                      : std::string();
    return network;
}

// NM.ActiveConnection: the wired connection that is up, and the Wi-Fi network
// this machine is on, the primary one if there are several; a hotspot is not
// a network this machine is on.
void WirelessStatus::updateActiveConnection()
{
    std::string name;
    std::string icon;
    bool wiredHwEnabled = false;
    bool wiredConnected = false;
    bool wiredPrimary = false;
    std::string wiredName;
    std::string wirelessLinkKey;
    std::string wirelessInterface;
    std::string wirelessAccessPoint;
    if (ready()) {
        for (const std::string &device : m_client->devices()) {
            if (m_client->deviceType(device) == nm::DeviceEthernet) {
                wiredHwEnabled = true;
                break;
            }
        }

        const auto primary = m_client->manager("PrimaryConnection").get<dbus::ObjectPath>();
        std::string chosen;
        std::string device;
        for (const std::string &active : m_client->activeConnections()) {
            const auto devices = m_client->property(active, nm::activeInterface, "Devices")
                                         .value<std::vector<dbus::ObjectPath>>();
            const std::string type =
                    m_client->property(active, nm::activeInterface, "Type").value<std::string>();
            if (m_client->property(active, nm::activeInterface, "State").value<uint32_t>()
                        != nm::ActiveActivated
                || devices.empty())
                continue;
            const bool isPrimary = primary && active == primary->path;

            if (type == "802-3-ethernet") {
                wiredConnected = true;
                if (wiredName.empty() || isPrimary) {
                    wiredPrimary = isPrimary;
                    wiredName = m_client->property(active, nm::activeInterface, "Id").value<std::string>();
                    if (wiredName.empty())
                        wiredName = m_client->property(devices.front().path, nm::deviceInterface, "Interface")
                                            .value<std::string>();
                }
                continue;
            }

            if (type != "802-11-wireless"
                || m_client->property(devices.front().path, nm::wirelessInterface, "Mode").value<uint32_t>()
                        == nm::ModeAp)
                continue;
            if (chosen.empty() || isPrimary) {
                chosen = active;
                device = devices.front().path;
            }
        }
        if (!chosen.empty()) {
            const auto accessPoint =
                    m_client->property(device, nm::wirelessInterface, "ActiveAccessPoint").get<dbus::ObjectPath>();
            const std::string path = accessPoint ? accessPoint->path : std::string();
            const auto bytes = m_client->property(path, nm::accessPointInterface, "Ssid")
                                       .value<std::vector<uint8_t>>();
            const std::string ssid(bytes.begin(), bytes.end());
            // A hidden network's access point has no name of its own; its profile does.
            name = nm::wifi::ssidHidden(ssid)
                    ? m_client->property(chosen, nm::activeInterface, "Id").value<std::string>()
                    : nm::wifi::ssidLabel(ssid);
            icon = nm::wifi::strengthIcon(
                    int(m_client->property(path, nm::accessPointInterface, "Strength").value<uint8_t>()));
            wirelessInterface = m_client->property(device, nm::deviceInterface, "Interface").value<std::string>();
            wirelessAccessPoint = path;
            wirelessLinkKey = wirelessInterface + "\n" + wirelessAccessPoint;
        }
    }
    if (wirelessLinkKey != m_wirelessLinkKey) {
        m_wirelessLinkKey = wirelessLinkKey;
        m_wirelessStandard.clear();
        m_iwProcess.reset();
        m_countryProcess.reset();
        m_countryScanProcess.reset();
        m_countryInterface = wirelessInterface;
        m_wirelessCountryCode.clear();
        if (!wirelessInterface.empty()) {
            m_countryProcess = std::make_unique<base::Process>(core::mainLoop());
            m_countryProcess->onFinished = [this, wirelessInterface](int exitCode, bool crashed) {
                if (wirelessInterface != m_countryInterface || !m_countryProcess)
                    return;
                const std::string country = !crashed && exitCode == 0
                        ? countryFromRegulatory(m_countryProcess->standardOutput()) : std::string();
                if (!country.empty()) {
                    m_wirelessCountryCode = country;
                    changed();
                    return;
                }
                m_countryScanProcess = std::make_unique<base::Process>(core::mainLoop());
                base::Process *process = m_countryScanProcess.get();
                process->onFinished = [this, wirelessInterface, process](int result, bool failed) {
                    if (wirelessInterface != m_countryInterface || m_countryScanProcess.get() != process)
                        return;
                    m_wirelessCountryCode = !failed && result == 0
                            ? countryFromAssociatedScan(process->standardOutput()) : std::string();
                    changed();
                };
                if (!process->start("iw", {"dev", wirelessInterface, "scan", "dump"}))
                    m_countryScanProcess.reset();
            };
            if (!m_countryProcess->start("iw", {"reg", "get"}))
                m_countryProcess.reset();
        }
        if (!wirelessInterface.empty()) {
            m_iwProcess = std::make_unique<base::Process>(core::mainLoop());
            m_iwProcess->onFinished = [this, wirelessLinkKey](int exitCode, bool crashed) {
                if (wirelessLinkKey != m_wirelessLinkKey || exitCode != 0 || crashed)
                    return;
                m_wirelessStandard = standardFromLink(m_iwProcess->standardOutput());
                changed();
            };
            if (!m_iwProcess->start("iw", {"dev", wirelessInterface, "link"}))
                m_iwProcess.reset();
        }
    }
    m_wirelessName = name;
    m_wirelessIcon = icon;
    m_wiredHwEnabled = wiredHwEnabled;
    m_wiredConnected = wiredConnected;
    m_wiredPrimary = wiredPrimary;
    m_wiredName = wiredName;
}

} // namespace bayu::shell
