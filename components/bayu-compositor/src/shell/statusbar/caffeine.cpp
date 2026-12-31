// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/caffeine.h"

#include <unistd.h>

namespace bayu::shell {

CaffeineController::~CaffeineController()
{
    disable();
}

void CaffeineController::enable(int durationSeconds)
{
    m_active = true;
    m_durationSeconds = durationSeconds > 0 ? durationSeconds : 0;
    if (m_durationSeconds > 0)
        m_expiresAt = std::chrono::steady_clock::now() + std::chrono::seconds(m_durationSeconds);
    else
        m_expiresAt = {};
}

void CaffeineController::disable()
{
    m_active = false;
    m_durationSeconds = 0;
    m_expiresAt = {};
    if (m_inhibitFd >= 0) {
        ::close(m_inhibitFd);
        m_inhibitFd = -1;
    }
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
        return "Caffeine OFF";
    const int rem = remainingSeconds();
    if (m_durationSeconds <= 0 || rem <= 0)
        return "Caffeine ON";
    const int mins = (rem + 59) / 60;
    return "Caffeine " + std::to_string(mins) + "m";
}

} // namespace bayu::shell
