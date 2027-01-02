// SPDX-FileCopyrightText: 2027 IGOS Nusantara
// SPDX-License-Identifier: GPL-3.0-or-later

#include "terminalmenu.h"

#include <cstdint>
#include <initializer_list>
#include <tuple>
#include <utility>

#include "base/event_loop.h"
#include "base/i18n.h"

namespace dbus = bayu::base::dbus;

namespace {

constexpr const char* kMenuPath = "/org/bayu/Terminal/Menu";
constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
constexpr const char* kRegistrar = "com.canonical.AppMenu.Registrar";
constexpr const char* kRegistrarPath = "/com/canonical/AppMenu/Registrar";

std::string dbusLabel(const std::string& label)
{
    std::string result;
    result.reserve(label.size());
    for (const char c : label) {
        result += c;
        if (c == '_')
            result += '_';
    }
    return result;
}

} // namespace

TerminalMenuExporter::TerminalMenuExporter(dbus::Connection* bus, std::function<void(int)> activate)
    : m_bus(bus)
    , m_activate(std::move(activate))
    , m_object(bus, kMenuPath, kMenuInterface)
{
    using bayu::i18n::tr;
    auto add = [this](int32_t id, std::string label, std::vector<int32_t> children = {},
                      std::vector<std::vector<std::string>> shortcut = {}) {
        Entry entry;
        entry.id = id;
        entry.label = std::move(label);
        entry.children = std::move(children);
        entry.shortcut = std::move(shortcut);
        m_entries.emplace(id, std::move(entry));
    };
    auto key = [](std::initializer_list<const char*> values) {
        std::vector<std::string> chord;
        for (const char* value : values)
            chord.emplace_back(value);
        return std::vector<std::vector<std::string>>{std::move(chord)};
    };

    // Keep the product name aligned with bayu-terminal.desktop's Name= so
    // the compositor can use this as the application's own menu entry.
    add(1, "Terminal", {2, 3, 4, 5});
    add(2, tr("Preferences…"));
    add(3, tr("About BAYU Terminal"));
    add(4, {});
    m_entries.at(4).separator = true;
    add(5, tr("Quit"));

    add(6, tr("File"), {7, 8, 9, 10, 11});
    add(7, tr("New Tab"), {}, key({"Control", "Shift", "t"}));
    add(8, tr("New Window"), {}, key({"Control", "Shift", "n"}));
    add(9, {});
    m_entries.at(9).separator = true;
    add(10, tr("Close Tab"));
    add(11, tr("Close Window"), {}, key({"Control", "Shift", "q"}));

    add(12, tr("Edit"), {13, 14, 15, 16, 17});
    add(13, tr("Copy"), {}, key({"Control", "Shift", "c"}));
    add(14, tr("Paste"), {}, key({"Control", "Shift", "v"}));
    add(15, tr("Select All"), {}, key({"Control", "Shift", "a"}));
    add(16, {});
    m_entries.at(16).separator = true;
    add(17, tr("Find…"), {}, key({"Control", "Shift", "f"}));

    add(18, tr("View"), {19, 20, 21, 22, 23});
    add(19, tr("Zoom In"), {}, key({"Control", "="}));
    add(20, tr("Zoom Out"), {}, key({"Control", "-"}));
    add(21, tr("Reset Zoom"), {}, key({"Control", "0"}));
    add(22, {});
    m_entries.at(22).separator = true;
    add(23, tr("Toggle Full Screen"), {}, key({"F11"}));
    m_rootEntries = {1, 6, 12, 18};

    m_object.addProperty("Version", [] { return uint32_t(3); });
    m_object.addProperty("TextDirection", [] { return std::string("ltr"); });
    m_object.addProperty("Status", [] { return std::string("normal"); });
    m_object.addProperty("IconThemePath", [] { return std::vector<std::string>(); });
    m_object.addMethod("GetLayout", "iias", "u(ia{sv}av)", [this](dbus::MethodCall& call) {
        int32_t parent = 0;
        int32_t depth = -1;
        std::vector<std::string> properties;
        call.read(parent, depth, properties);
        if (parent != 0 && !find(parent)) {
            call.replyError("com.canonical.dbusmenu.Error", "No such item");
            return;
        }
        call.reply(m_revision, layout(parent, depth));
    });
    m_object.addMethod("GetGroupProperties", "aias", "a(ia{sv})", [this](dbus::MethodCall& call) {
        std::vector<int32_t> ids;
        std::vector<std::string> requested;
        call.read(ids, requested);
        std::vector<std::tuple<int32_t, dbus::VariantMap>> result;
        for (int32_t id : ids) {
            if (const Entry* entry = find(id))
                result.emplace_back(id, properties(*entry));
        }
        call.reply(result);
    });
    m_object.addMethod("GetProperty", "is", "v", [this](dbus::MethodCall& call) {
        int32_t id = 0;
        std::string name;
        call.read(id, name);
        const Entry* entry = find(id);
        if (!entry) {
            call.replyError("com.canonical.dbusmenu.Error", "No such item");
            return;
        }
        const dbus::VariantMap values = properties(*entry);
        const auto found = values.find(name);
        call.reply(found == values.end() ? dbus::Variant(std::string()) : found->second);
    });
    m_object.addMethod("Event", "isvu", "", [this](dbus::MethodCall& call) {
        int32_t id = 0;
        std::string event;
        dbus::Variant data;
        uint32_t timestamp = 0;
        call.read(id, event, data, timestamp);
        call.reply();
        if (event != "clicked" || !find(id) || !m_activate)
            return;
        bayu::base::EventLoop::current()->post([activate = m_activate, id, alive = m_alive] {
            if (*alive)
                activate(id);
        });
    });
    m_object.addMethod("AboutToShow", "i", "b", [this](dbus::MethodCall& call) {
        int32_t id = 0;
        call.read(id);
        if (id != 0 && !find(id)) {
            call.replyError("com.canonical.dbusmenu.Error", "No such item");
            return;
        }
        call.reply(true);
    });
    m_object.addSignal("LayoutUpdated", "ui");
    m_object.addSignal("ItemsPropertiesUpdated", "a(ia{sv})a(ias)");
    m_object.addSignal("ItemActivationRequested", "iu");
    m_object.publish();

    m_registrar = bus->watchName(kRegistrar, [this, alive = m_alive](const std::string& owner) {
        if (*alive && !owner.empty())
            registerWindow();
    });
}

TerminalMenuExporter::~TerminalMenuExporter()
{
    *m_alive = false;
    dbus::Proxy registrar(m_bus, kRegistrar, kRegistrarPath, kRegistrar);
    registrar.send("UnregisterWindow", uint32_t(1));
}

void TerminalMenuExporter::registerWindow()
{
    dbus::Proxy registrar(m_bus, kRegistrar, kRegistrarPath, kRegistrar);
    // The compositor resolves menus by the exporting process when a Wayland
    // client has no explicit appmenu address. A nonzero id marks this as an
    // application menu rather than the desktop's id 0 registration.
    registrar.send("RegisterWindow", uint32_t(1), dbus::ObjectPath{kMenuPath});
}

const TerminalMenuExporter::Entry* TerminalMenuExporter::find(int32_t id) const
{
    const auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : &it->second;
}

dbus::VariantMap TerminalMenuExporter::properties(const Entry& entry) const
{
    dbus::VariantMap result;
    if (entry.separator)
        result["type"] = dbus::Variant(std::string("separator"));
    else
        result["label"] = dbus::Variant(dbusLabel(entry.label));
    if (!entry.children.empty())
        result["children-display"] = dbus::Variant(std::string("submenu"));
    if (!entry.shortcut.empty())
        result["shortcut"] = dbus::Variant(entry.shortcut);
    return result;
}

TerminalMenuExporter::Layout TerminalMenuExporter::layout(int32_t id, int depth) const
{
    dbus::VariantMap itemProperties;
    std::vector<int32_t> children;
    if (id == 0) {
        itemProperties["children-display"] = dbus::Variant(std::string("submenu"));
        children = m_rootEntries;
    } else if (const Entry* entry = find(id)) {
        itemProperties = properties(*entry);
        children = entry->children;
    }

    std::vector<dbus::Variant> items;
    if (depth != 0) {
        for (const int32_t child : children)
            items.emplace_back(dbus::Variant(layout(child, depth - 1)));
    }
    return {id, std::move(itemProperties), std::move(items)};
}
