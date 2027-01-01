// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windows.h"

#include <algorithm>
#include <cstdint>

#include "base/event_loop.h"
#include "base/dbus.h"
#include "TerminalSession.h"
#include "ui/application.h"
#include "ui/window.h"

Windows::Windows(TerminalSettings& settings, bayu::base::dbus::Connection* bus)
    : m_settings(settings)
    , m_bus(bus)
{
}

Windows::~Windows()
{
    // Before the settings go: the windows read them while closing.
    m_windows.clear();
}

TerminalWindow* Windows::create(TerminalWindow::Options options)
{
    m_windows.push_back(std::make_unique<TerminalWindow>(*this, m_settings, std::move(options)));
    TerminalWindow* window = m_windows.back().get();
    window->window().show();
    updateTabBadge();
    return window;
}

void Windows::updateTabBadge()
{
    if (!m_bus)
        return;

    int64_t count = 0;
    for (const auto& window : m_windows)
        count += window->tabCount();

    bayu::base::dbus::VariantMap properties;
    properties["count"] = bayu::base::dbus::Variant(count);
    properties["count-visible"] = bayu::base::dbus::Variant(count > 0);
    m_bus->emitSignal("/org/bayu/Terminal", "com.canonical.Unity.LauncherEntry", "Update",
                      std::string("application://bayu-terminal.desktop"), properties);
}

void Windows::newWindow(const std::string& activationToken, const std::string& workdir,
                        const std::vector<std::string>& command)
{
    TerminalWindow::Options options;
    options.startDirectory = workdir.empty() ? "$PWD" : workdir;
    options.command = command;
    TerminalWindow* window = create(std::move(options));
    if (!activationToken.empty())
        window->window().activate(activationToken);
}

void Windows::newTab(const std::string& activationToken, const std::string& workdir,
                     const std::vector<std::string>& command)
{
    const auto active = std::find_if(m_windows.rbegin(), m_windows.rend(),
                                     [](const auto& window) { return window->window().isActive(); });
    if (active == m_windows.rend()) {
        newWindow(activationToken, workdir, command);
        return;
    }
    if (workdir.empty() && command.empty()) {
        (*active)->openNewTab();
    } else {
        TerminalPage* page = (*active)->currentPage();
        const std::string directory = workdir.empty() && page ? page->session().currentDir()
                                                              : (workdir.empty() ? "$HOME" : workdir);
        (*active)->openTab(directory, command, (*active)->tabCount());
    }
    if (!activationToken.empty())
        (*active)->window().activate(activationToken);
}

void Windows::release(TerminalWindow* window)
{
    auto found = std::find_if(m_windows.begin(), m_windows.end(),
                              [window](const auto& owned) { return owned.get() == window; });
    if (found == m_windows.end())
        return;

    std::shared_ptr<TerminalWindow> released(std::move(*found));
    m_windows.erase(found);
    updateTabBadge();
    bayu::base::EventLoop::current()->post([released, this] {
        // The last window takes the application with it.
        if (m_windows.empty())
            bayu::ui::Application::instance()->quit();
    });
}
