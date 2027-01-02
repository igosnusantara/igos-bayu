// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include "shell/statusbar/system_stats_popover.h"

#include <algorithm>
#include <cstdio>

#include "core/main_loop.h"
#include "shell/controlcenter/panel_style.h"
#include "shell/shell.h"
#include "shell/shell_window.h"
#include "toolkit/compositor_colors.h"
#include "ui/embedded_window.h"
#include "ui/keys.h"
#include "ui/painter.h"
#include "shell/common/paint_text.h"
#include "ui/scroll_view.h"
#include "ui/theme.h"

namespace bayu::shell {

namespace {

constexpr double kPad = 12.0;
constexpr double kGap = 10.0;
constexpr double kCpuHeight = 170.0;
constexpr double kMemoryHeight = 96.0;
constexpr double kNetworkHeight = 108.0;
constexpr double kBatteryHeight = 76.0;
constexpr double kDiskHeight = 78.0;
constexpr double kGpuHeight = 62.0;
ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

ui::Color mutedText()
{
    return toolkit::BayuSurfaceTokens::current().textSecondary;
}

void drawProgressBar(ui::Painter &painter, ui::RectF rect, double ratio, ui::Color track, ui::Color fill)
{
    const double r = rect.height * 0.5;
    painter.drawRoundedRect(rect, {r, 0, ui::Corners::Circular}, track);
    const double w = std::clamp(ratio, 0.0, 1.0) * rect.width;
    if (w > 1.0)
        painter.drawRoundedRect({rect.x, rect.y, w, rect.height}, {r, 0, ui::Corners::Circular}, fill);
}

} // namespace

class SystemStatsPopover::ContentView final : public ui::View
{
public:
    explicit ContentView(SystemStatsMonitor &monitor)
        : m_monitor(monitor)
    {
    }

    bool acceptsPointer() const override { return true; }

    double heightForWidth(double) const override
    {
        const auto &s = m_monitor.last();
        double h = kPad;
        h += kCpuHeight + kGap;
        h += kMemoryHeight + kGap;
        h += kNetworkHeight + kGap;
        if (s.hasBattery)
            h += kBatteryHeight + kGap;
        h += kDiskHeight + kGap;
        h += kGpuHeight + kPad;
        return h;
    }

    ui::SizeF sizeHint() const override { return {double(kWidth), heightForWidth(kWidth)}; }

protected:
    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button == ui::MouseButton::Left && m_resetRect.contains(event.position)) {
            m_monitor.resetNetworkBaseline();
            requestPaint();
        }
    }

    void paint(ui::Painter &painter) override
    {
        const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
        const ui::Color text = tokens.textPrimary;
        const ui::Color muted = mutedText();
        const ui::Color accent = tokens.accent;
        const ui::Color track = tokens.separator;
        const double cardW = geometry().width - kPad * 2;
        const auto &s = m_monitor.last();

        double y = kPad;

        // 1. CPU card
        {
            const ui::RectF card {kPad, y, cardW, kCpuHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 10, 120, 20}, "CPU", text, 13.0, 700, ui::Label::TextAlignment::Left);
            char pctBuf[16];
            std::snprintf(pctBuf, sizeof(pctBuf), "%.0f%%", s.cpuPercent);
            paintText(painter, {card.right() - 92, card.y + 6, 80, 26}, pctBuf, accent, 18.0, 700, ui::Label::TextAlignment::Right);

            // Sparkline
            const ui::RectF spark {card.x + 12, card.y + 34, card.width - 24, 30};
            painter.drawRoundedRect(spark, {6, 0, ui::Corners::Circular}, track);
            if (s.cpuHistory.size() >= 2) {
                ui::Path path;
                const size_t n = s.cpuHistory.size();
                for (size_t i = 0; i < n; ++i) {
                    const double px = spark.x + (double(i) / double(n - 1)) * spark.width;
                    const double py = spark.bottom() - (std::clamp(s.cpuHistory[i], 0.0, 100.0) / 100.0) * (spark.height - 4.0) - 2.0;
                    if (i == 0)
                        path.moveTo(px, py);
                    else
                        path.lineTo(px, py);
                }
                painter.strokePath(path, accent, 1.8, ui::LineCap::Round, ui::LineJoin::Round);
            }

            // 4-column breakdown: System | User | Nice | Temp
            const double colW = (card.width - 24) / 4.0;
            const double by = card.y + 70;
            const char *labels[4] = {"System", "User", "Nice", "Temp"};
            char vals[4][20];
            std::snprintf(vals[0], sizeof(vals[0]), "%.1f%%", s.cpuSystemPercent);
            std::snprintf(vals[1], sizeof(vals[1]), "%.1f%%", s.cpuUserPercent);
            std::snprintf(vals[2], sizeof(vals[2]), "%.1f%%", s.cpuNicePercent);
            if (s.tempCelsius)
                std::snprintf(vals[3], sizeof(vals[3]), "%.0f°C", *s.tempCelsius);
            else
                std::snprintf(vals[3], sizeof(vals[3]), "—");
            for (int i = 0; i < 4; ++i) {
                const double cx = card.x + 12 + i * colW;
                paintText(painter, {cx, by, colW, 13}, labels[i], muted, 10.0, 500, ui::Label::TextAlignment::Left);
                paintText(painter, {cx, by + 13, colW, 15}, vals[i], text, 11.0, 600, ui::Label::TextAlignment::Left);
            }

            // Top 5 processes
            double py = by + 34;
            for (size_t i = 0; i < s.topProcesses.size() && i < 5; ++i) {
                const auto &p = s.topProcesses[i];
                paintText(painter, {card.x + 12, py, card.width - 80, 12}, p.name, muted, 10.0, 500, ui::Label::TextAlignment::Left);
                char pBuf[16];
                std::snprintf(pBuf, sizeof(pBuf), "%.1f%%", p.cpuPercent);
                paintText(painter, {card.right() - 62, py, 50, 12}, pBuf, text, 10.0, 600, ui::Label::TextAlignment::Right);
                py += 12.0;
            }
            y += card.height + kGap;
        }

        // 2. Memory card
        {
            const ui::RectF card {kPad, y, cardW, kMemoryHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 10, 120, 18}, "Memory", text, 13.0, 700, ui::Label::TextAlignment::Left);
            const uint64_t usedKb = s.ramTotalKb > s.ramAvailableKb ? s.ramTotalKb - s.ramAvailableKb : 0;
            const std::string usageStr = SystemStatsMonitor::formatBytes(usedKb * 1024) + " / " +
                                         SystemStatsMonitor::formatBytes(s.ramTotalKb * 1024);
            paintText(painter, {card.right() - 180, card.y + 10, 168, 18}, usageStr, muted, 10.5, 600, ui::Label::TextAlignment::Right);

            drawProgressBar(painter, {card.x + 12, card.y + 34, card.width - 24, 8}, s.ramPercent / 100.0, track, accent);

            const double colW = (card.width - 24) / 3.0;
            const uint64_t swapUsedKb = s.swapTotalKb > s.swapFreeKb ? s.swapTotalKb - s.swapFreeKb : 0;
            paintText(painter, {card.x + 12, card.y + 50, colW, 13}, "Cached", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12, card.y + 64, colW, 15}, SystemStatsMonitor::formatBytes(s.ramCachedKb * 1024),
                             text, 11.0, 600, ui::Label::TextAlignment::Left);

            paintText(painter, {card.x + 12 + colW, card.y + 50, colW, 13}, "Buffers", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12 + colW, card.y + 64, colW, 15},
                             SystemStatsMonitor::formatBytes(s.ramBuffersKb * 1024), text, 11.0, 600, ui::Label::TextAlignment::Left);

            paintText(painter, {card.x + 12 + colW * 2, card.y + 50, colW, 13}, "Swap", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12 + colW * 2, card.y + 64, colW, 15},
                             SystemStatsMonitor::formatBytes(swapUsedKb * 1024), text, 11.0, 600, ui::Label::TextAlignment::Left);
            y += card.height + kGap;
        }

        // 3. Network card (with session totals + Reset button)
        {
            const ui::RectF card {kPad, y, cardW, kNetworkHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 10, 120, 18}, "Network", text, 13.0, 700, ui::Label::TextAlignment::Left);

            m_resetRect = {card.right() - 62, card.y + 8, 50, 20};
            painter.drawRoundedRect(m_resetRect, {10, 0, ui::Corners::Circular}, track);
            paintText(painter, m_resetRect, "Reset", text, 10.0, 600, ui::Label::TextAlignment::Center);

            const double halfW = (card.width - 24) / 2.0;
            paintText(painter, {card.x + 12, card.y + 34, halfW, 13}, "In (Download)", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12, card.y + 48, halfW, 16}, SystemStatsMonitor::formatRate(s.netRxRateBps),
                             text, 12.0, 600, ui::Label::TextAlignment::Left);

            paintText(painter, {card.x + 12 + halfW, card.y + 34, halfW, 13}, "Out (Upload)", muted, 10.0, 500, ui::Label::TextAlignment::Left);
            paintText(painter, {card.x + 12 + halfW, card.y + 48, halfW, 16}, SystemStatsMonitor::formatRate(s.netTxRateBps),
                             text, 12.0, 600, ui::Label::TextAlignment::Left);

            const uint64_t totalSession = s.netRxSessionBytes + s.netTxSessionBytes;
            char sessBuf[96];
            std::snprintf(sessBuf, sizeof(sessBuf), "In %s  ·  Out %s  ·  Total %s",
                          SystemStatsMonitor::formatBytes(s.netRxSessionBytes).c_str(),
                          SystemStatsMonitor::formatBytes(s.netTxSessionBytes).c_str(),
                          SystemStatsMonitor::formatBytes(totalSession).c_str());
            paintText(painter, {card.x + 12, card.y + 76, card.width - 24, 18}, sessBuf, muted, 10.0, 500, ui::Label::TextAlignment::Left);
            y += card.height + kGap;
        }

        // 4. Battery card (hidden if no battery)
        if (s.hasBattery) {
            const ui::RectF card {kPad, y, cardW, kBatteryHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 10, 120, 18}, "Battery", text, 13.0, 700, ui::Label::TextAlignment::Left);
            char batBuf[32];
            std::snprintf(batBuf, sizeof(batBuf), "%d%% · %s", s.batteryPercent,
                          s.batteryStatus.empty() ? "Unknown" : s.batteryStatus.c_str());
            paintText(painter, {card.right() - 160, card.y + 10, 148, 18}, batBuf, text, 11.0, 600, ui::Label::TextAlignment::Right);

            char detailBuf[64];
            if (s.batteryCycleCount >= 0)
                std::snprintf(detailBuf, sizeof(detailBuf), "Health: %s  ·  Cycles: %d",
                              s.batteryHealth.empty() ? "—" : s.batteryHealth.c_str(), s.batteryCycleCount);
            else
                std::snprintf(detailBuf, sizeof(detailBuf), "Health: %s",
                              s.batteryHealth.empty() ? "—" : s.batteryHealth.c_str());
            paintText(painter, {card.x + 12, card.y + 42, card.width - 24, 18}, detailBuf, muted, 10.5, 500,
                             ui::Label::TextAlignment::Left);
            y += card.height + kGap;
        }

        // 5. Disk card
        {
            const ui::RectF card {kPad, y, cardW, kDiskHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 8, card.width - 24, 18}, "Disk (/)", text, 13.0, 700,
                      ui::Label::TextAlignment::Left);
            if (!s.diskDeviceLabel.empty())
                paintText(painter, {card.x + 12, card.y + 28, card.width - 24, 16}, s.diskDeviceLabel,
                          muted, 11.0, 600, ui::Label::TextAlignment::Left);
            const uint64_t used = s.diskTotalBytes > s.diskFreeBytes ? s.diskTotalBytes - s.diskFreeBytes : 0;
            const std::string dStr = "Used: " + SystemStatsMonitor::formatBytes(used) +
                                     "  ·  Free: " + SystemStatsMonitor::formatBytes(s.diskFreeBytes);
            paintText(painter, {card.x + 12, card.y + 52, card.width - 24, 18}, dStr, muted, 11.0, 500, ui::Label::TextAlignment::Left);
            y += card.height + kGap;
        }

        // 6. GPU card
        {
            const ui::RectF card {kPad, y, cardW, kGpuHeight};
            painter.drawRoundedRect(card, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
            paintText(painter, {card.x + 12, card.y + 10, 160, 18}, s.gpuName.empty() ? "GPU" : s.gpuName, text, 13.0, 700,
                             ui::Label::TextAlignment::Left);
            char gBuf[16];
            if (s.gpuPercent)
                std::snprintf(gBuf, sizeof(gBuf), "%.0f%%", *s.gpuPercent);
            else
                std::snprintf(gBuf, sizeof(gBuf), "—");
            paintText(painter, {card.right() - 72, card.y + 10, 60, 18}, gBuf, accent, 13.0, 700, ui::Label::TextAlignment::Right);
            if (s.gpuPercent)
                drawProgressBar(painter, {card.x + 12, card.y + 38, card.width - 24, 6}, *s.gpuPercent / 100.0, track,
                                accent);
        }
    }

private:
    SystemStatsMonitor &m_monitor;
    ui::RectF m_resetRect;
};

SystemStatsPopover::SystemStatsPopover(SystemStatsMonitor &monitor)
    : m_monitor(monitor)
    , m_timer(core::mainLoop())
{
    m_timer.setInterval(std::chrono::milliseconds(1500));
    m_timer.onTimeout = [this] {
        if (!m_open || !m_content)
            return;
        m_monitor.sampleDetailed();
        m_content->requestPaint();
    };
}

SystemStatsPopover::~SystemStatsPopover()
{
    close();
}

void SystemStatsPopover::toggle(ShellWindow *parent, const base::Point &position)
{
    if (m_open)
        close();
    else
        open(parent, position);
}

void SystemStatsPopover::open(ShellWindow *parent, const base::Point &position)
{
    if (!parent || !parent->window())
        return;
    close();
    m_parent = parent;
    m_monitor.sampleDetailed();

    m_geometry = base::Rect(position.x() - kWidth / 2, position.y() + 6, kWidth, 0);

    const base::Rect pr = parent->geometry();
    ui::PopupPlacement popup;
    popup.anchorRect = {double(m_geometry.x() - pr.x()), double(m_geometry.y() - pr.y()), 1, 1};
    popup.anchor = ui::PopupAnchor::TopLeft;
    popup.gravity = ui::PopupAnchor::BottomRight;
    popup.flipX = popup.flipY = popup.slide = false;

    m_window = ui::Window::createPopup(parent->window(), popup, true);
    auto scroll = std::make_unique<ui::ScrollView>();
    m_scroll = scroll.get();
    m_scroll->setElastic(false);
    m_content = m_scroll->setContent<ContentView>(m_monitor);
    const int contentHeight = int(m_content->heightForWidth(kWidth));
    int availableHeight = contentHeight;
    if (const Shell::Output *output = parent->shell()->output(parent->outputName())) {
        const base::Rect workArea = parent->shell()->workArea(*output);
        const int belowAnchor = workArea.bottom() - m_geometry.y() - int(kPad);
        if (belowAnchor > 0)
            availableHeight = std::min(contentHeight, belowAnchor);
    }
    m_geometry = base::Rect(m_geometry.x(), m_geometry.y(), kWidth, std::max(1, availableHeight));
    m_window->setContentView(std::move(scroll));
    m_window->resize({double(m_geometry.width()), double(m_geometry.height())});
    m_window->setBackgroundBlur({0, 0, double(m_geometry.width()), double(m_geometry.height())},
                                panel::popoverRadius());
    m_window->onCloseRequested = [this] { close(); };
    m_window->addShortcut(0, ui::key::Escape, [this] { close(); });

    m_open = true;
    m_window->show();
    applyGlass();
    m_timer.start();
}

void SystemStatsPopover::close()
{
    m_open = false;
    m_timer.stop();
    m_content = nullptr;
    m_scroll = nullptr;
    m_window.reset();
    m_parent = nullptr;
}

void SystemStatsPopover::applyGlass()
{
    // Theme-adaptive glass surface is painted by the card backgrounds and compositor popup glass.
    if (m_content)
        m_content->requestPaint();
}

} // namespace bayu::shell
