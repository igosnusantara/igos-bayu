// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_CAFFEINE_H_
#define BAYU_SHELL_STATUSBAR_CAFFEINE_H_

#include <chrono>
#include <functional>
#include <string>
#include <utility>

namespace bayu::shell {

// Tracks Caffeine idle-inhibition state and optional auto-expiry timer.
// Releases the inhibitor cleanly on disable() or destruction.
class CaffeineController
{
public:
    CaffeineController() = default;
    ~CaffeineController();

    CaffeineController(const CaffeineController &) = delete;
    CaffeineController &operator=(const CaffeineController &) = delete;

    // durationSeconds == 0 means stay active until manually turned off.
    void enable(int durationSeconds = 0);
    void disable();
    void toggle();

    bool isActive() const { return m_active; }
    int durationSeconds() const { return m_durationSeconds; }
    int remainingSeconds() const;
    void setInhibitionCallbacks(std::function<void()> acquire, std::function<void()> release)
    {
        m_acquire = std::move(acquire);
        m_release = std::move(release);
    }

    // Returns true if an active timer expired and Caffeine was turned off.
    bool checkExpired();

    std::string statusText() const;
    std::string toolTipText() const;

private:
    bool m_active = false;
    int m_durationSeconds = 0;
    std::chrono::steady_clock::time_point m_expiresAt {};
    std::function<void()> m_acquire;
    std::function<void()> m_release;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_CAFFEINE_H_
