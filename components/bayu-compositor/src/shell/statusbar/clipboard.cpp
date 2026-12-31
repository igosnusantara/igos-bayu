// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/clipboard.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>

namespace bayu::shell {

namespace {

std::string cacheHome()
{
    if (const char *xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg)
        return xdg;
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::string(home) + "/.cache";
    return "/tmp";
}

std::string toLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string jsonEscape(const std::string &s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += c; break;
        }
    }
    return out;
}

std::string jsonUnescape(const std::string &s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char next = s[++i];
            switch (next) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            default: out += next; break;
            }
        } else {
            out += s[i];
        }
    }
    return out;
}

int64_t nowSeconds()
{
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

} // namespace

std::string ClipboardManager::cachePath()
{
    return cacheHome() + "/bayu/clipboard.json";
}

bool ClipboardManager::isSensitiveMime(const std::string &mimeHint)
{
    if (mimeHint.empty())
        return false;
    const std::string lower = toLower(mimeHint);
    return lower.find("password") != std::string::npos
            || lower.find("x-kde-passwordmanagerhint") != std::string::npos
            || lower.find("secret") != std::string::npos;
}

void ClipboardManager::configure(int maxItems, bool persistHistory)
{
    m_maxItems = std::clamp(maxItems, 5, 100);
    m_persistHistory = persistHistory;
    trimToLimit();
    if (m_persistHistory)
        load();
}

bool ClipboardManager::addEntry(const std::string &text, const std::string &mimeHint)
{
    if (text.empty() || isSensitiveMime(mimeHint))
        return false;

    bool pinned = false;
    const auto it = std::find_if(m_entries.begin(), m_entries.end(),
                                 [&text](const StatusClipboardEntry &e) { return e.text == text; });
    if (it != m_entries.end()) {
        pinned = it->pinned;
        m_entries.erase(it);
    }

    StatusClipboardEntry entry;
    entry.text = text;
    entry.pinned = pinned;
    entry.timestamp = nowSeconds();
    m_entries.insert(m_entries.begin(), std::move(entry));
    trimToLimit();

    if (m_persistHistory)
        save();
    return true;
}

void ClipboardManager::togglePin(size_t index)
{
    if (index >= m_entries.size())
        return;
    m_entries[index].pinned = !m_entries[index].pinned;
    if (m_persistHistory)
        save();
}

void ClipboardManager::removeEntry(size_t index)
{
    if (index >= m_entries.size())
        return;
    m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(index));
    if (m_persistHistory)
        save();
}

void ClipboardManager::clear(bool keepPinned)
{
    if (!keepPinned) {
        m_entries.clear();
    } else {
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                       [](const StatusClipboardEntry &e) { return !e.pinned; }),
                        m_entries.end());
    }
    if (m_persistHistory)
        save();
}

std::vector<size_t> ClipboardManager::search(const std::string &query) const
{
    std::vector<size_t> result;
    const std::string q = toLower(query);
    for (size_t i = 0; i < m_entries.size(); ++i) {
        if (q.empty() || toLower(m_entries[i].text).find(q) != std::string::npos)
            result.push_back(i);
    }
    return result;
}

void ClipboardManager::trimToLimit()
{
    if (static_cast<int>(m_entries.size()) <= m_maxItems)
        return;
    for (auto it = m_entries.end(); it != m_entries.begin() && static_cast<int>(m_entries.size()) > m_maxItems;) {
        --it;
        if (!it->pinned)
            it = m_entries.erase(it);
    }
}

bool ClipboardManager::load(const std::string &path)
{
    const std::string filePath = path.empty() ? cachePath() : path;
    std::ifstream in(filePath);
    if (!in.is_open())
        return false;

    m_entries.clear();
    std::string line;
    StatusClipboardEntry current;
    bool inObject = false;
    while (std::getline(in, line)) {
        if (line.find('{') != std::string::npos) {
            current = StatusClipboardEntry{};
            inObject = true;
            continue;
        }
        if (line.find('}') != std::string::npos && inObject) {
            if (!current.text.empty())
                m_entries.push_back(std::move(current));
            inObject = false;
            continue;
        }
        if (!inObject)
            continue;
        const size_t tPos = line.find("\"text\": \"");
        if (tPos != std::string::npos) {
            const size_t start = tPos + 9;
            const size_t end = line.rfind('"');
            if (end > start)
                current.text = jsonUnescape(line.substr(start, end - start));
        } else if (line.find("\"pinned\": true") != std::string::npos) {
            current.pinned = true;
        } else if (const size_t tsPos = line.find("\"timestamp\": "); tsPos != std::string::npos) {
            try {
                current.timestamp = std::stoll(line.substr(tsPos + 13));
            } catch (...) {
                current.timestamp = 0;
            }
        }
    }
    trimToLimit();
    return true;
}

bool ClipboardManager::save(const std::string &path) const
{
    const std::string filePath = path.empty() ? cachePath() : path;
    std::error_code ec;
    const std::filesystem::path p(filePath);
    if (p.has_parent_path())
        std::filesystem::create_directories(p.parent_path(), ec);

    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open())
        return false;

    out << "[\n";
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const auto &e = m_entries[i];
        out << "  {\n";
        out << "    \"text\": \"" << jsonEscape(e.text) << "\",\n";
        out << "    \"pinned\": " << (e.pinned ? "true" : "false") << ",\n";
        out << "    \"timestamp\": " << e.timestamp << "\n";
        out << "  }" << (i + 1 < m_entries.size() ? "," : "") << "\n";
    }
    out << "]\n";
    out.close();

    // Enforce private permissions (0600) for clipboard history.
    ::chmod(filePath.c_str(), S_IRUSR | S_IWUSR);
    return true;
}

} // namespace bayu::shell
