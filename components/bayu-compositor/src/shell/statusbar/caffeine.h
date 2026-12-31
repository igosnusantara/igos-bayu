// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#ifndef BAYU_SHELL_STATUSBAR_CAFFEINE_H_
#define BAYU_SHELL_STATUSBAR_CAFFEINE_H_

#include <chrono>
#include <string>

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

    // Returns true if an active timer expired and Caffeine was turned off.
    bool checkExpired();

    std::string statusText() const;

private:
    bool m_active = false;
    int m_durationSeconds = 0;
    std::chrono::steady_clock::time_point m_expiresAt {};
    int m_inhibitFd = -1;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_STATUSBAR_CAFFEINE_H_
