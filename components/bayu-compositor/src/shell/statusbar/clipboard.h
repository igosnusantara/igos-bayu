// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_CLIPBOARD_H_
#define BAYU_SHELL_STATUSBAR_CLIPBOARD_H_

#include <cstdint>
#include <string>
#include <vector>

namespace bayu::shell {

struct StatusClipboardEntry
{
    std::string text;
    bool pinned = false;
    int64_t timestamp = 0;
};

// Lightweight clipboard history manager backed optionally by
// $XDG_CACHE_HOME/bayu/clipboard.json (mode 0600).
class ClipboardManager
{
public:
    ClipboardManager() = default;

    void configure(int maxItems, bool persistHistory);
    int maxItems() const { return m_maxItems; }
    bool persistHistory() const { return m_persistHistory; }

    // Returns true if the entry was added or updated.
    // Entries with sensitive MIME hints (e.g. x-kde-passwordManagerHint) are ignored.
    bool addEntry(const std::string &text, const std::string &mimeHint = {});
    void togglePin(size_t index);
    void removeEntry(size_t index);
    void clear(bool keepPinned = true);

    const std::vector<StatusClipboardEntry> &entries() const { return m_entries; }
    std::vector<size_t> search(const std::string &query) const;

    static std::string cachePath();
    bool load(const std::string &path = {});
    bool save(const std::string &path = {}) const;

    static bool isSensitiveMime(const std::string &mimeHint);

private:
    void trimToLimit();

    int m_maxItems = 30;
    bool m_persistHistory = false;
    std::vector<StatusClipboardEntry> m_entries;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_CLIPBOARD_H_
