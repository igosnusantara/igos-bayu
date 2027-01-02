// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/network_speed_popover.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/main_loop.h"
#include "shell/controlcenter/panel_style.h"
#include "shell/shell_window.h"
#include "toolkit/compositor_colors.h"
#include "ui/embedded_window.h"
#include "ui/keys.h"
#include "ui/painter.h"
#include "shell/common/paint_text.h"
#include "ui/theme.h"

namespace bayu::shell {

namespace {

constexpr double kPad = 12.0;
constexpr double kGap = 10.0;
constexpr double kHeaderHeight = 42.0;
constexpr double kRateCardHeight = 72.0;
constexpr double kHistoryCardHeight = 102.0;
constexpr double kSessionCardHeight = 74.0;
constexpr ui::Color kDownloadGreen {34, 197, 94, 255};
constexpr ui::Color kUploadBlue {59, 130, 246, 255};

ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

ui::Color mutedText()
{
    return toolkit::BayuSurfaceTokens::current().textSecondary;
}

std::string ifaceKind(const std::string &name)
{
    if (name.rfind("wl", 0) == 0)
        return "Wi-Fi";
    if (name.rfind("en", 0) == 0 || name.rfind("eth", 0) == 0)
        return "Ethernet";
    return "Network";
}

void copyToClipboard(const std::string &text)
{
    if (text.empty())
        return;
    const std::string cmd = "printf '%s' '" + text + "' | wl-copy 2>/dev/null &";
    [[maybe_unused]] const int rc = std::system(cmd.c_str());
}

} // namespace

class NetworkSpeedPopover::ContentView final : public ui::View
{
public:
    explicit ContentView(NetworkSpeedMonitor &monitor)
        : m_monitor(monitor)
        , m_copiedTimer(core::mainLoop())
    {
        m_copiedTimer.setSingleShot(true);
        m_copiedTimer.setInterval(std::chrono::milliseconds(1500));
        m_copiedTimer.onTimeout = [this] {
            m_copied = false;
            requestPaint();
        };
    }

    bool acceptsPointer() const override { return true; }
    ui::SizeF sizeHint() const override
    {
        const double height = 2 * kPad + kHeaderHeight + (kRateCardHeight + kGap)
                + (kHistoryCardHeight + kGap) + kSessionCardHeight;
        return {double(NetworkSpeedPopover::kWidth), height};
    }

protected:
    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        if (m_resetRect.contains(event.position)) {
            m_monitor.resetSession();
            requestPaint();
        } else if (m_ipRect.width > 0 && m_ipRect.contains(event.position)) {
            const auto &ip = m_monitor.last().localIp;
            if (!ip.empty()) {
                copyToClipboard(ip);
                m_copied = true;
                m_copiedTimer.start();
                requestPaint();
            }
        }
    }

    void paint(ui::Painter &painter) override
    {
        const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
        const ui::Color text = tokens.textPrimary;
        const ui::Color muted = mutedText();
        const ui::Color track = tokens.separator;
        const double w = geometry().width;
        const double cardW = w - kPad * 2;
        const auto &s = m_monitor.last();

        double y = kPad;

        // 1. Header: title, status, and clickable Local IP
        paintText(painter, {kPad, y, 160, 20}, "Network Speed", text, 14.0, 700, ui::Label::TextAlignment::Left);
        if (!s.localIp.empty()) {
            const std::string ipLabel = m_copied ? "Copied" : s.localIp;
            m_ipRect = {w - kPad - 120, y, 120, 20};
            painter.drawRoundedRect(m_ipRect, {8, 0, ui::Corners::Circular}, track);
            paintText(painter, m_ipRect, ipLabel, m_copied ? kDownloadGreen : text, 10.5, 600, ui::Label::TextAlignment::Center);
        } else {
            m_ipRect = {};
        }

        const std::string statusLine = s.online
            ? ("● " + ifaceKind(s.interfaceName) + " · " + s.interfaceName + " · Connected")
            : "● Disconnected";
        paintText(painter, {kPad, y + 20, cardW, 16}, statusLine, s.online ? kDownloadGreen : muted, 10.5, 500,
                         ui::Label::TextAlignment::Left);
        y += kHeaderHeight;

        // 2. Two side-by-side speed cards (Download green / Upload blue)
        {
            const double halfW = (cardW - kGap) * 0.5;
            const ui::RectF dlCard {kPad, y, halfW, kRateCardHeight};
            const ui::RectF ulCard {kPad + halfW + kGap, y, halfW, kRateCardHeight};

            painter.drawRoundedRect(dlCard, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {dlCard.x + 12, dlCard.y + 10, halfW - 24, 16}, "↓ Download", kDownloadGreen, 11.5, 600,
                             ui::Label::TextAlignment::Left);
            paintText(painter, {dlCard.x + 12, dlCard.y + 32, halfW - 24, 28},
                             NetworkSpeedMonitor::formatRate(s.rxBytesPerSec), text, 19.0, 700, ui::Label::TextAlignment::Left);

            painter.drawRoundedRect(ulCard, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {ulCard.x + 12, ulCard.y + 10, halfW - 24, 16}, "↑ Upload", kUploadBlue, 11.5, 600,
                             ui::Label::TextAlignment::Left);
            paintText(painter, {ulCard.x + 12, ulCard.y + 32, halfW - 24, 28},
                             NetworkSpeedMonitor::formatRate(s.txBytesPerSec), text, 19.0, 700, ui::Label::TextAlignment::Left);
            y += kRateCardHeight + kGap;
        }

        // 3. 60-second sparkline card
        {
            const ui::RectF card {kPad, y, cardW, kHistoryCardHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());

            double maxVal = 1024.0;
            for (double v : s.rxHistory)
                maxVal = std::max(maxVal, v);
            for (double v : s.txHistory)
                maxVal = std::max(maxVal, v);

            const std::string leftLbl = s.interfaceName.empty() ? "All traffic · last 60 s"
                                                                : (s.interfaceName + " · last 60 s");
            const std::string rightLbl = "max " + NetworkSpeedMonitor::formatRate(maxVal);
            paintText(painter, {card.x + 12, card.y + 8, 170, 14}, leftLbl, muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.right() - 120, card.y + 8, 108, 14}, rightLbl, muted, 10.0, 500,
                             ui::Label::TextAlignment::Right);

            const ui::RectF chart {card.x + 12, card.y + 28, card.width - 24, 62.0};
            painter.drawRoundedRect(chart, {6, 0, ui::Corners::Circular}, track);

            auto drawSeries = [&](const std::vector<double> &hist, ui::Color color) {
                if (hist.size() < 2)
                    return;
                ui::Path path;
                const size_t n = hist.size();
                for (size_t i = 0; i < n; ++i) {
                    const double px = chart.x + (double(i) / double(n - 1)) * chart.width;
                    const double py = chart.bottom() - std::clamp(hist[i] / maxVal, 0.0, 1.0) * (chart.height - 6.0) - 3.0;
                    if (i == 0)
                        path.moveTo(px, py);
                    else
                        path.lineTo(px, py);
                }
                painter.strokePath(path, color, 1.8, ui::LineCap::Round, ui::LineJoin::Round);
            };
            drawSeries(s.rxHistory, kDownloadGreen);
            drawSeries(s.txHistory, kUploadBlue);
            y += card.height + kGap;
        }

        // 4. Session summary card (Received / Sent / Peak) + Reset button
        {
            const ui::RectF card {kPad, y, cardW, kSessionCardHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 8, 120, 16}, "Session", text, 11.5, 600, ui::Label::TextAlignment::Left);

            m_resetRect = {card.right() - 62, card.y + 7, 50, 18};
            painter.drawRoundedRect(m_resetRect, {9, 0, ui::Corners::Circular}, track);
            paintText(painter, m_resetRect, "Reset", text, 10.0, 600, ui::Label::TextAlignment::Center);

            const double colW = (card.width - 24) / 3.0;
            const double ry = card.y + 32;
            const double peak = std::max(s.peakRxBytesPerSec, s.peakTxBytesPerSec);

            paintText(painter, {card.x + 12, ry, colW, 13}, "Received", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12, ry + 14, colW, 16}, NetworkSpeedMonitor::formatBytes(s.totalRxBytes),
                             kDownloadGreen, 11.5, 700, ui::Label::TextAlignment::Left);

            paintText(painter, {card.x + 12 + colW, ry, colW, 13}, "Sent", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12 + colW, ry + 14, colW, 16}, NetworkSpeedMonitor::formatBytes(s.totalTxBytes),
                             kUploadBlue, 11.5, 700, ui::Label::TextAlignment::Left);

            paintText(painter, {card.x + 12 + colW * 2, ry, colW, 13}, "Peak", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12 + colW * 2, ry + 14, colW, 16}, NetworkSpeedMonitor::formatRate(peak), text,
                             11.5, 700, ui::Label::TextAlignment::Left);
        }
    }

private:
    NetworkSpeedMonitor &m_monitor;
    ui::RectF m_resetRect;
    ui::RectF m_ipRect;
    bool m_copied = false;
    base::Timer m_copiedTimer;
};

NetworkSpeedPopover::NetworkSpeedPopover(NetworkSpeedMonitor &monitor)
    : m_monitor(monitor)
    , m_timer(core::mainLoop())
{
    m_timer.setInterval(std::chrono::seconds(1));
    m_timer.onTimeout = [this] {
        if (!m_open || !m_content)
            return;
        m_monitor.sample();
        m_content->requestPaint();
    };
}

NetworkSpeedPopover::~NetworkSpeedPopover()
{
    close();
}

void NetworkSpeedPopover::toggle(ShellWindow *parent, const base::Point &position)
{
    if (m_open)
        close();
    else
        open(parent, position);
}

void NetworkSpeedPopover::open(ShellWindow *parent, const base::Point &position)
{
    if (!parent || !parent->window())
        return;
    close();
    m_parent = parent;
    m_monitor.sample();

    const base::Rect pr = parent->geometry();
    ui::PopupPlacement popup;
    popup.anchorRect = {double(position.x() - kWidth / 2 - pr.x()), double(position.y() + 6 - pr.y()), 1, 1};
    popup.anchor = ui::PopupAnchor::TopLeft;
    popup.gravity = ui::PopupAnchor::BottomRight;
    popup.flipX = popup.flipY = popup.slide = false;

    m_window = ui::Window::createPopup(parent->window(), popup, true);
    auto content = std::make_unique<ContentView>(m_monitor);
    m_content = content.get();
    m_window->setContentView(std::move(content));
    const ui::SizeF contentSize = m_content->sizeHint();
    m_window->resize(contentSize);
    m_window->setBackgroundBlur({0, 0, contentSize.width, contentSize.height}, panel::popoverRadius());
    m_window->onCloseRequested = [this] { close(); };
    m_window->addShortcut(0, ui::key::Escape, [this] { close(); });

    m_open = true;
    m_window->show();
    m_timer.start();
}

void NetworkSpeedPopover::close()
{
    m_open = false;
    m_timer.stop();
    m_content = nullptr;
    m_window.reset();
    m_parent = nullptr;
}

} // namespace bayu::shell
