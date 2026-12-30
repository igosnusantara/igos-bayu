// Copyright 2026 IGOS Nusantara
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <chrono>

#include "base/dbus/connection.h"
#include "base/dbus/proxy.h"
#include "base/signal.h"
#include "base/timer.h"

namespace bayu::shell {

// Holds a systemd-logind idle+sleep inhibit lock while active.
// Left-click toggles ON/OFF indefinitely; right-click selects a duration.
class CaffeineController
{
public:
    enum class Duration {
        Indefinite = 0,
        Minutes15 = 15,
        Minutes30 = 30,
        Hour1 = 60,
        Hours2 = 120,
    };

    explicit CaffeineController(base::dbus::Connection *systemBus);
    ~CaffeineController();

    bool isActive() const { return m_active; }
    Duration activeDuration() const { return m_duration; }

    void toggle();
    void activate(Duration duration = Duration::Indefinite);
    void deactivate();

    base::Signal<> changed;

private:
    bool acquireInhibitor();
    void releaseInhibitor();

    base::dbus::Proxy m_logind;
    base::Timer m_timer;
    int m_inhibitFd = -1;
    bool m_active = false;
    Duration m_duration = Duration::Indefinite;
};

} // namespace bayu::shell
