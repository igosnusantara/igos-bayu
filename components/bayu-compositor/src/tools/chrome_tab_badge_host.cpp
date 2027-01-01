// Copyright 2027 Igos Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/dbus.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr uint32_t kMaximumMessageSize = 1024 * 1024;
constexpr std::array<std::string_view, 10> kDesktopIds {
    "google-chrome.desktop", "google-chrome-stable.desktop", "chrome.desktop",
    "chromium.desktop", "chromium-browser.desktop", "com.google.Chrome.desktop",
    "google-chrome-beta.desktop", "google-chrome-unstable.desktop",
    "chromium-freeworld.desktop", "org.chromium.Chromium.desktop",
};

bool readExact(void *data, size_t size)
{
    auto *bytes = static_cast<unsigned char *>(data);
    while (size > 0) {
        const size_t read = std::fread(bytes, 1, size, stdin);
        if (read == 0)
            return false;
        bytes += read;
        size -= read;
    }
    return true;
}

std::optional<int64_t> tabCount(std::string_view json)
{
    const size_t key = json.find("\"count\"");
    if (key == std::string_view::npos)
        return std::nullopt;
    size_t offset = key + 7;
    while (offset < json.size() && (json[offset] == ' ' || json[offset] == '\t' || json[offset] == '\n'))
        ++offset;
    if (offset == json.size() || json[offset++] != ':')
        return std::nullopt;
    while (offset < json.size() && (json[offset] == ' ' || json[offset] == '\t' || json[offset] == '\n'))
        ++offset;
    uint64_t value = 0;
    const char *begin = json.data() + offset;
    const char *end = json.data() + json.size();
    const auto [after, error] = std::from_chars(begin, end, value);
    if (error != std::errc() || after == begin || value > uint64_t(std::numeric_limits<int64_t>::max()))
        return std::nullopt;
    const char *tail = after;
    while (tail < end && (*tail == ' ' || *tail == '\t' || *tail == '\n' || *tail == '\r'))
        ++tail;
    if (tail < end && *tail != ',' && *tail != '}')
        return std::nullopt;
    return int64_t(value);
}

void publish(const bayu::base::dbus::Connection *bus, int64_t count)
{
    if (!bus)
        return;
    bayu::base::dbus::VariantMap properties;
    properties["count"] = bayu::base::dbus::Variant(count);
    properties["count-visible"] = bayu::base::dbus::Variant(count > 0);
    for (const std::string_view id : kDesktopIds) {
        bus->emitSignal("/org/bayu/ChromeTabBadge", "com.canonical.Unity.LauncherEntry", "Update",
                        std::string("application://") + std::string(id), properties);
    }
}

} // namespace

int main()
{
    const bayu::base::dbus::Connection *bus = bayu::base::dbus::Connection::session();
    for (;;) {
        std::array<unsigned char, 4> header {};
        const size_t first = std::fread(header.data(), 1, header.size(), stdin);
        if (first == 0 && std::feof(stdin))
            return 0;
        if (first != header.size()) {
            if (!readExact(header.data() + first, header.size() - first))
                return 1;
        }
        const uint32_t length = uint32_t(header[0]) | uint32_t(header[1]) << 8
                | uint32_t(header[2]) << 16 | uint32_t(header[3]) << 24;
        if (length == 0 || length > kMaximumMessageSize)
            return 1;
        std::string message(length, '\0');
        if (!readExact(message.data(), message.size()))
            return 1;
        if (const std::optional<int64_t> count = tabCount(message))
            publish(bus, *count);
    }
}
