// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/clipboard_history.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>

#include "base/json.h"

namespace bayu::shell {

namespace {

std::string toLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

} // namespace

ClipboardHistory::ClipboardHistory(size_t maxItems, bool persistHistory)
    : m_maxItems(std::clamp<size_t>(maxItems, 5, 200))
    , m_persistHistory(persistHistory)
{
    if (m_persistHistory)
        load();
}

void ClipboardHistory::setMaxItems(size_t maxItems)
{
    m_maxItems = std::clamp<size_t>(maxItems, 5, 200);
    trim();
    if (m_persistHistory)
        save();
    changed();
}

void ClipboardHistory::setPersistHistory(bool persist)
{
    m_persistHistory = persist;
    if (persist)
        save();
}

bool ClipboardHistory::isSensitiveMime(const std::string &mimeType)
{
    const std::string lower = toLower(mimeType);
    return lower == "x-kde-passwordmanagerhint"
            || lower.find("password") != std::string::npos
            || lower.find("secret") != std::string::npos;
}

std::string ClipboardHistory::cachePath()
{
    if (const char *xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg)
        return std::string(xdg) + "/bayu/clipboard.json";
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.cache/bayu/clipboard.json";
    return {};
}

bool ClipboardHistory::record(const std::string &text, const std::vector<std::string> &mimeTypes)
{
    if (text.empty())
        return false;
    for (const std::string &mime : mimeTypes) {
        if (isSensitiveMime(mime))
            return false;
    }

    auto existing = std::find_if(m_entries.begin(), m_entries.end(),
                                 [&text](const ClipboardEntry &e) { return e.text == text; });
    bool pinned = false;
    if (existing != m_entries.end()) {
        pinned = existing->pinned;
        m_entries.erase(existing);
    }

    m_entries.insert(m_entries.begin(), ClipboardEntry {text, pinned});
    trim();
    if (m_persistHistory)
        save();
    changed();
    return true;
}

void ClipboardHistory::setPinned(size_t index, bool pinned)
{
    if (index >= m_entries.size())
        return;
    m_entries[index].pinned = pinned;
    if (m_persistHistory)
        save();
    changed();
}

void ClipboardHistory::remove(size_t index)
{
    if (index >= m_entries.size())
        return;
    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(index));
    if (m_persistHistory)
        save();
    changed();
}

void ClipboardHistory::clear(bool keepPinned)
{
    if (!keepPinned) {
        m_entries.clear();
    } else {
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                       [](const ClipboardEntry &e) { return !e.pinned; }),
                        m_entries.end());
    }
    if (m_persistHistory)
        save();
    changed();
}

std::vector<size_t> ClipboardHistory::searchIndices(const std::string &query) const
{
    std::vector<size_t> result;
    const std::string needle = toLower(query);
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (needle.empty() || toLower(m_entries[i].text).find(needle) != std::string::npos)
            result.push_back(i);
    }
    return result;
}

void ClipboardHistory::trim()
{
    while (m_entries.size() > m_maxItems) {
        auto it = m_entries.end();
        while (it != m_entries.begin()) {
            --it;
            if (!it->pinned) {
                m_entries.erase(it);
                break;
            }
        }
        if (it == m_entries.begin() && m_entries.size() > m_maxItems)
            break;
    }
}

bool ClipboardHistory::load()
{
    const std::string path = cachePath();
    if (path.empty())
        return false;
    std::ifstream file(path);
    if (!file.is_open())
        return false;
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    auto parsed = base::json::Value::parse(content);
    if (!parsed || !parsed->isArray())
        return false;
    m_entries.clear();
    for (const auto &item : parsed->toArray()) {
        if (!item.isObject())
            continue;
        std::string text = item["text"].toString();
        if (!text.empty())
            m_entries.push_back({std::move(text), item["pinned"].toBool()});
    }
    trim();
    return true;
}

bool ClipboardHistory::save() const
{
    const std::string path = cachePath();
    if (path.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    if (ec)
        return false;

    base::json::Value::Array arr;
    for (const auto &entry : m_entries) {
        arr.push_back(base::json::Value::object({
            {"text", entry.text},
            {"pinned", entry.pinned},
        }));
    }
    const std::string payload = base::json::Value(std::move(arr)).serialize();
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open())
        return false;
    out << payload;
    out.close();
    ::chmod(path.c_str(), S_IRUSR | S_IWUSR); // 0600
    return true;
}

} // namespace bayu::shell
