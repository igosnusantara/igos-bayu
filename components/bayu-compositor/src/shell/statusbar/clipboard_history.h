// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "base/signal.h"

namespace bayu::shell {

struct ClipboardEntry {
    std::string text;
    bool pinned = false;
};

// Stores recent text clipboard entries in memory (and optionally in
// $XDG_CACHE_HOME/bayu/clipboard.json with 0600 permissions).
// Entries carrying sensitive MIME hints are never recorded.
class ClipboardHistory
{
public:
    explicit ClipboardHistory(size_t maxItems = 30, bool persistHistory = false);

    void setMaxItems(size_t maxItems);
    void setPersistHistory(bool persist);

    static bool isSensitiveMime(const std::string &mimeType);
    static std::string cachePath();

    // Returns true if the entry was added or promoted.
    bool record(const std::string &text, const std::vector<std::string> &mimeTypes = {});
    void setPinned(size_t index, bool pinned);
    void remove(size_t index);
    void clear(bool keepPinned = true);

    const std::vector<ClipboardEntry> &entries() const { return m_entries; }
    std::vector<size_t> searchIndices(const std::string &query) const;

    bool load();
    bool save() const;

    base::Signal<> changed;

private:
    void trim();

    size_t m_maxItems = 30;
    bool m_persistHistory = false;
    std::vector<ClipboardEntry> m_entries;
};

} // namespace bayu::shell
