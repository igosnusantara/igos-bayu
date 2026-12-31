// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/caffeine.h"

namespace bayu::shell {

CaffeineController::~CaffeineController()
{
    disable();
}

void CaffeineController::enable(int durationSeconds)
{
    if (!m_active && m_acquire)
        m_acquire();
    m_active = true;
    m_durationSeconds = durationSeconds > 0 ? durationSeconds : 0;
    if (m_durationSeconds > 0)
        m_expiresAt = std::chrono::steady_clock::now() + std::chrono::seconds(m_durationSeconds);
    else
        m_expiresAt = {};
}

void CaffeineController::disable()
{
    if (m_active && m_release)
        m_release();
    m_active = false;
    m_durationSeconds = 0;
    m_expiresAt = {};
}

void CaffeineController::toggle()
{
    if (m_active)
        disable();
    else
        enable(0);
}

int CaffeineController::remainingSeconds() const
{
    if (!m_active || m_durationSeconds <= 0)
        return 0;
    const auto now = std::chrono::steady_clock::now();
    if (now >= m_expiresAt)
        return 0;
    return static_cast<int>(
            std::chrono::duration_cast<std::chrono::seconds>(m_expiresAt - now).count());
}

bool CaffeineController::checkExpired()
{
    if (!m_active || m_durationSeconds <= 0)
        return false;
    if (std::chrono::steady_clock::now() >= m_expiresAt) {
        disable();
        return true;
    }
    return false;
}

std::string CaffeineController::statusText() const
{
    if (!m_active)
        return "Caffeine is inactive";
    const int rem = remainingSeconds();
    if (m_durationSeconds <= 0)
        return "Caffeine is active (Indefinitely)";
    const int mins = (rem + 59) / 60;
    return "Caffeine is active (" + std::to_string(mins) + "m remaining)";
}

std::string CaffeineController::toolTipText() const
{
    if (!m_active)
        return "Caffeine: Inactive";
    if (m_durationSeconds <= 0)
        return "Caffeine: Active (Indefinitely)";
    const int rem = remainingSeconds();
    const int mins = (rem + 59) / 60;
    return "Caffeine: Active (" + std::to_string(mins) + "m remaining)";
}

} // namespace bayu::shell
