// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windows.h"

#include <algorithm>
#include <cstdint>

#include "base/event_loop.h"
#include "base/dbus.h"
#include "TerminalSession.h"
#include "TerminalView.h"
#include "terminalmenu.h"
#include "terminalpage.h"
#include "terminalpane.h"
#include "ui/application.h"
#include "ui/window.h"

Windows::Windows(TerminalSettings& settings, bayu::base::dbus::Connection* bus)
    : m_settings(settings)
    , m_bus(bus)
{
    if (m_bus) {
        m_menuExporter = std::make_unique<TerminalMenuExporter>(m_bus, [this](int id) {
            activateMenuAction(id);
        });
    }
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

void Windows::activateMenuAction(int id)
{
    auto active = std::find_if(m_windows.rbegin(), m_windows.rend(),
                               [](const auto& window) { return window->window().isActive(); });
    TerminalWindow* target = active == m_windows.rend() ? m_lastActive : active->get();
    if (!target)
        return;
    TerminalWindow& window = *target;
    TerminalPage* page = window.currentPage();
    TerminalPane* pane = page ? page->currentPane() : nullptr;

    switch (id) {
    case 2: window.showSettings(); break;
    case 3: window.showAbout(); break;
    case 5: quit(); break;
    case 7: window.openNewTab(); break;
    case 8: window.newWindow(); break;
    case 10: window.closeCurrentTab(); break;
    case 11: window.close(); break;
    case 13: if (pane) pane->terminal()->copyClipboard(); break;
    case 14: if (pane) pane->terminal()->pasteClipboard(); break;
    case 15: if (pane) pane->terminal()->selectAll(); break;
    case 17: if (pane) pane->openFind(); break;
    case 19: window.zoom(1); break;
    case 20: window.zoom(-1); break;
    case 21: window.zoom(0); break;
    case 23: window.toggleFullScreen(); break;
    default: break;
    }
}

void Windows::noteActiveWindow(TerminalWindow* window)
{
    m_lastActive = window;
}

void Windows::quit()
{
    std::vector<TerminalWindow*> windows;
    windows.reserve(m_windows.size());
    for (const auto& window : m_windows)
        windows.push_back(window.get());
    for (TerminalWindow* window : windows)
        window->close();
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

    if (m_lastActive == window) {
        m_lastActive = nullptr;
        for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it) {
            if (it->get() != window && (*it)->window().isActive()) {
                m_lastActive = it->get();
                break;
            }
        }
    }

    std::shared_ptr<TerminalWindow> released(std::move(*found));
    m_windows.erase(found);
    updateTabBadge();
    bayu::base::EventLoop::current()->post([released, this] {
        // The last window takes the application with it.
        if (m_windows.empty())
            bayu::ui::Application::instance()->quit();
    });
}
