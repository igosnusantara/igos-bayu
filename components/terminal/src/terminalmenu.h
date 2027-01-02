// SPDX-FileCopyrightText: 2027 IGOS Nusantara
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "base/dbus.h"

class TerminalMenuExporter
{
public:
    explicit TerminalMenuExporter(bayu::base::dbus::Connection* bus,
                                  std::function<void(int)> activate);
    ~TerminalMenuExporter();

    TerminalMenuExporter(const TerminalMenuExporter&) = delete;
    TerminalMenuExporter& operator=(const TerminalMenuExporter&) = delete;

private:
    struct Entry {
        int32_t id = 0;
        std::string label;
        bool separator = false;
        std::vector<int32_t> children;
        std::vector<std::vector<std::string>> shortcut;
    };
    using Layout = std::tuple<int32_t, bayu::base::dbus::VariantMap,
                              std::vector<bayu::base::dbus::Variant>>;

    void registerWindow();
    const Entry* find(int32_t id) const;
    bayu::base::dbus::VariantMap properties(const Entry& entry) const;
    Layout layout(int32_t id, int depth) const;

    bayu::base::dbus::Connection* m_bus;
    std::function<void(int)> m_activate;
    bayu::base::dbus::Object m_object;
    std::map<int32_t, Entry> m_entries;
    std::vector<int32_t> m_rootEntries;
    uint32_t m_revision = 1;
    bayu::base::dbus::NameWatch m_registrar;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};
