// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/world_clock_widget.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

#include "core/main_loop.h"
#include "toolkit/compositor_colors.h"
#include "ui/painter.h"
#include "shell/common/paint_text.h"
#include "ui/theme.h"

namespace bayu::shell {

namespace {

constexpr double kCardRadius = 18.0;
constexpr double kPadding = 12.0;
constexpr double kCardHeight = 132.0;
constexpr double kDialDiameter = 68.0;
constexpr double kPi = 3.14159265358979323846;

struct CityZone {
    const char *label;
    const char *tz;
};

constexpr std::array<CityZone, 3> kCities = {{
    {"New York", "America/New_York"},
    {"London", "Europe/London"},
    {"Jakarta", "Asia/Jakarta"},
}};

ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

int sundayInMonth(int year, int month, int ordinal)
{
    using namespace std::chrono;
    const sys_days first = std::chrono::year{year} / std::chrono::month{unsigned(month)} / std::chrono::day{1};
    const unsigned weekday = std::chrono::weekday{first}.c_encoding();
    return 1 + int((7 - weekday) % 7) + (ordinal - 1) * 7;
}

int lastSundayInMonth(int year, int month)
{
    using namespace std::chrono;
    const year_month_day_last lastDate = std::chrono::year{year}
            / month_day_last{std::chrono::month{unsigned(month)}};
    const sys_days last = lastDate;
    const unsigned weekday = std::chrono::weekday{last}.c_encoding();
    return int(unsigned(lastDate.day())) - int(weekday);
}

std::time_t utcAt(int year, int month, int day, int hour)
{
    using namespace std::chrono;
    const sys_days date = std::chrono::year{year} / std::chrono::month{unsigned(month)}
            / std::chrono::day{unsigned(day)};
    return system_clock::to_time_t(date + hours{hour});
}

std::tm timeInZone(std::time_t now, const char *tz)
{
    std::tm utc {};
    gmtime_r(&now, &utc);
    const int year = utc.tm_year + 1900;
    int offsetHours = 7;
    if (std::string(tz) == "America/New_York") {
        const std::time_t dstStart = utcAt(year, 3, sundayInMonth(year, 3, 2), 7);
        const std::time_t dstEnd = utcAt(year, 11, sundayInMonth(year, 11, 1), 6);
        offsetHours = now >= dstStart && now < dstEnd ? -4 : -5;
    } else if (std::string(tz) == "Europe/London") {
        const std::time_t dstStart = utcAt(year, 3, lastSundayInMonth(year, 3), 1);
        const std::time_t dstEnd = utcAt(year, 10, lastSundayInMonth(year, 10), 1);
        offsetHours = now >= dstStart && now < dstEnd ? 1 : 0;
    }
    const std::time_t local = now + offsetHours * 3600;
    std::tm out {};
    gmtime_r(&local, &out);
    return out;
}

void drawHand(ui::Painter &painter, double cx, double cy, double angleRad, double length, double width,
              ui::Color color)
{
    const double dx = std::sin(angleRad);
    const double dy = -std::cos(angleRad);
    const double px = -dy * (width * 0.5);
    const double py = dx * (width * 0.5);

    ui::Path path;
    path.moveTo(cx - px, cy - py);
    path.lineTo(cx + dx * length - px * 0.5, cy + dy * length - py * 0.5);
    path.lineTo(cx + dx * length + px * 0.5, cy + dy * length + py * 0.5);
    path.lineTo(cx + px, cy + py);
    path.close();
    painter.fillPath(path, color);
}

} // namespace

WorldClockWidget::WorldClockWidget()
    : m_timer(core::mainLoop())
{
    m_timer.setInterval(std::chrono::seconds(1));
    m_timer.onTimeout = [this] { requestPaint(); };
}

void WorldClockWidget::setActive(bool active)
{
    if (active) {
        requestPaint();
        if (!m_timer.isActive())
            m_timer.start();
    } else {
        m_timer.stop();
    }
}

double WorldClockWidget::heightForWidth(double) const
{
    return kCardHeight;
}

ui::SizeF WorldClockWidget::sizeHint() const
{
    return {356.0, kCardHeight};
}

void WorldClockWidget::paint(ui::Painter &painter)
{
    const ui::Theme &theme = ui::Theme::current();
    const ui::RectF rect = localRect();
    if (rect.width <= 0 || rect.height <= 0)
        return;

    painter.drawRoundedRect(rect, {kCardRadius, 0, ui::themeCorners()}, cardBg());

    const std::time_t now = std::time(nullptr);
    const double colW = (rect.width - kPadding * 2) / double(kCities.size());
    const ui::Color textColor = theme.text;
    const ui::Color mutedColor = ui::Color {textColor.r, textColor.g, textColor.b, uint8_t(textColor.a * 0.60)};

    for (size_t i = 0; i < kCities.size(); ++i) {
        const auto &city = kCities[i];
        const std::tm local = timeInZone(now, city.tz);
        const bool isDay = (local.tm_hour >= 6 && local.tm_hour < 18);

        const double cellX = kPadding + double(i) * colW;
        const double dialX = cellX + (colW - kDialDiameter) * 0.5;
        const double dialY = kPadding;
        const double cx = dialX + kDialDiameter * 0.5;
        const double cy = dialY + kDialDiameter * 0.5;
        const double r = kDialDiameter * 0.5;

        // Dial background: light during day (06:00-17:59), dark at night (18:00-05:59)
        const ui::Color dialBg = isDay ? ui::Color {248, 249, 252, 245} : ui::Color {28, 30, 38, 245};
        const ui::Color tickColor = isDay ? ui::Color {30, 35, 45, 160} : ui::Color {230, 235, 245, 160};
        const ui::Color handColor = isDay ? ui::Color {24, 28, 36, 255} : ui::Color {242, 244, 248, 255};
        const ui::Color secColor = theme.highlight;

        painter.drawRoundedRect({dialX, dialY, kDialDiameter, kDialDiameter}, {r, 0, ui::Corners::Circular}, dialBg);

        // 12 hour tick marks
        for (int h = 0; h < 12; ++h) {
            const double ang = h * (kPi / 6.0);
            const bool major = (h % 3 == 0);
            const double inner = r - (major ? 7.0 : 4.5);
            const double outer = r - 2.5;
            const double x1 = cx + std::sin(ang) * inner;
            const double y1 = cy - std::cos(ang) * inner;
            const double x2 = cx + std::sin(ang) * outer;
            const double y2 = cy - std::cos(ang) * outer;
            ui::Path tick;
            tick.moveTo(x1, y1);
            tick.lineTo(x2, y2);
            painter.strokePath(tick, tickColor, major ? 1.6 : 1.0);
        }

        // Clock hands
        const double secAng = (local.tm_sec / 60.0) * 2.0 * kPi;
        const double minAng = ((local.tm_min + local.tm_sec / 60.0) / 60.0) * 2.0 * kPi;
        const double hourAng = (((local.tm_hour % 12) + local.tm_min / 60.0) / 12.0) * 2.0 * kPi;

        drawHand(painter, cx, cy, hourAng, r * 0.48, 2.8, handColor);
        drawHand(painter, cx, cy, minAng, r * 0.68, 2.0, handColor);
        drawHand(painter, cx, cy, secAng, r * 0.76, 1.1, secColor);

        // Center dot
        painter.drawRoundedRect({cx - 2.5, cy - 2.5, 5.0, 5.0}, {2.5, 0, ui::Corners::Circular}, secColor);

        // City label + digital time
        paintText(painter, {cellX, dialY + kDialDiameter + 6.0, colW, 16.0}, city.label, textColor, 11.5, 600,
                         ui::Label::TextAlignment::Center);
        char timeBuf[16];
        std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", local.tm_hour, local.tm_min);
        paintText(painter, {cellX, dialY + kDialDiameter + 22.0, colW, 14.0}, timeBuf, mutedColor, 10.5, 500,
                         ui::Label::TextAlignment::Center);
    }
}

} // namespace bayu::shell
