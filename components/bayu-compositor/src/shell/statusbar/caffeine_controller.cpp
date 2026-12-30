// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/statusbar/caffeine_controller.h"

#include <unistd.h>

#include "base/logging.h"

namespace bayu::shell {

namespace dbus = base::dbus;

static const base::LogCategory cfCaffeine("bayu.shell.caffeine");

CaffeineController::CaffeineController(dbus::Connection *systemBus)
    : m_logind(systemBus, "org.freedesktop.login1", "/org/freedesktop/login1",
               "org.freedesktop.login1.Manager")
{
    m_timer.setSingleShot(true);
    m_timer.onTimeout = [this] { deactivate(); };
}

CaffeineController::~CaffeineController()
{
    releaseInhibitor();
}

void CaffeineController::toggle()
{
    if (m_active)
        deactivate();
    else
        activate(Duration::Indefinite);
}

void CaffeineController::activate(Duration duration)
{
    m_timer.stop();
    m_duration = duration;
    if (!m_active) {
        if (!acquireInhibitor())
            return;
        m_active = true;
    }
    if (duration != Duration::Indefinite) {
        m_timer.start(std::chrono::minutes(static_cast<int>(duration)));
    }
    CF_INFO(cfCaffeine) << "Caffeine enabled (duration min:" << static_cast<int>(duration) << ")";
    changed();
}

void CaffeineController::deactivate()
{
    m_timer.stop();
    if (!m_active && m_inhibitFd < 0)
        return;
    releaseInhibitor();
    m_active = false;
    m_duration = Duration::Indefinite;
    CF_INFO(cfCaffeine) << "Caffeine disabled";
    changed();
}

bool CaffeineController::acquireInhibitor()
{
    if (m_inhibitFd >= 0)
        return true;
    auto reply = m_logind.call("Inhibit", std::string("idle:sleep"),
                               std::string("BAYU Caffeine"),
                               std::string("Keep display awake"),
                               std::string("block"));
    auto fd = reply.takeFd();
    if (!fd || *fd < 0) {
        CF_WARNING(cfCaffeine) << "Failed to acquire logind idle/sleep inhibitor";
        return false;
    }
    m_inhibitFd = *fd;
    return true;
}

void CaffeineController::releaseInhibitor()
{
    if (m_inhibitFd >= 0) {
        ::close(m_inhibitFd);
        m_inhibitFd = -1;
    }
}

} // namespace bayu::shell
