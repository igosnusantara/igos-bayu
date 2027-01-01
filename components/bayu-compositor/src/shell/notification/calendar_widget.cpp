// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/calendar_widget.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <string>

#include "base/i18n.h"
#include "base/locale.h"
#include "toolkit/compositor_colors.h"
#include "ui/painter.h"
#include "shell/common/paint_text.h"
#include "ui/theme.h"

namespace bayu::shell {

using bayu::i18n::tr;

namespace {

constexpr double kCardRadius = 18.0;
constexpr double kPadding = 14.0;
constexpr double kHeaderHeight = 28.0;
constexpr double kWeekdayHeight = 22.0;
constexpr double kCellHeight = 26.0;
constexpr int kRows = 6;

constexpr std::array<const char *, 7> kWeekdayNames = {
    "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa",
};

bool isLeapYear(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int daysInMonth(int y, int m)
{
    static constexpr std::array<int, 12> kDays = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
    };
    if (m == 2 && isLeapYear(y))
        return 29;
    return kDays[size_t(m - 1)];
}

// 0 = Sunday .. 6 = Saturday
int firstWeekdayOfMonth(int y, int m)
{
    std::tm tm {};
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = 1;
    tm.tm_hour = 12;
    std::mktime(&tm);
    return tm.tm_wday;
}

ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

} // namespace

CalendarWidget::CalendarWidget()
{
    updateToday();
    m_year = m_todayYear;
    m_month = m_todayMonth;
}

void CalendarWidget::updateToday()
{
    const std::time_t now = std::time(nullptr);
    std::tm local {};
    localtime_r(&now, &local);
    m_todayYear = local.tm_year + 1900;
    m_todayMonth = local.tm_mon + 1;
    m_todayDay = local.tm_mday;
}

void CalendarWidget::goToToday()
{
    updateToday();
    m_year = m_todayYear;
    m_month = m_todayMonth;
    requestPaint();
}

void CalendarWidget::shiftMonth(int delta)
{
    m_month += delta;
    while (m_month < 1) {
        m_month += 12;
        --m_year;
    }
    while (m_month > 12) {
        m_month -= 12;
        ++m_year;
    }
    requestPaint();
}

double CalendarWidget::heightForWidth(double) const
{
    return kPadding * 2 + kHeaderHeight + 4.0 + kWeekdayHeight + kCellHeight * kRows;
}

ui::SizeF CalendarWidget::sizeHint() const
{
    return {356.0, heightForWidth(356.0)};
}

ui::RectF CalendarWidget::prevRect() const
{
    return {kPadding, kPadding, 26.0, kHeaderHeight};
}

ui::RectF CalendarWidget::nextRect() const
{
    return {geometry().width - kPadding - 26.0, kPadding, 26.0, kHeaderHeight};
}

ui::RectF CalendarWidget::todayRect() const
{
    const bool isCurrentMonth = (m_year == m_todayYear && m_month == m_todayMonth);
    if (isCurrentMonth)
        return {};
    return {geometry().width - kPadding - 26.0 - 48.0, kPadding + 4.0, 44.0, 20.0};
}

ui::RectF CalendarWidget::headerRect() const
{
    const double left = prevRect().right() + 4.0;
    const double right = todayRect().width > 0 ? todayRect().x - 4.0 : nextRect().x - 4.0;
    return {left, kPadding, std::max(0.0, right - left), kHeaderHeight};
}

CalendarWidget::HitZone CalendarWidget::hitTest(ui::PointF pos) const
{
    if (prevRect().contains(pos))
        return HitZone::PrevMonth;
    if (nextRect().contains(pos))
        return HitZone::NextMonth;
    if (todayRect().width > 0 && todayRect().contains(pos))
        return HitZone::TodayButton;
    if (headerRect().contains(pos))
        return HitZone::Header;
    return HitZone::None;
}

void CalendarWidget::pointerMove(const ui::PointerEvent &event)
{
    const HitZone zone = hitTest(event.position);
    if (zone != m_hovered) {
        m_hovered = zone;
        requestPaint();
    }
}

void CalendarWidget::pointerLeave()
{
    if (m_hovered != HitZone::None) {
        m_hovered = HitZone::None;
        requestPaint();
    }
}

void CalendarWidget::pointerPress(const ui::PointerEvent &event)
{
    if (event.button != ui::MouseButton::Left)
        return;
    const HitZone zone = hitTest(event.position);
    if (zone == HitZone::PrevMonth) {
        shiftMonth(-1);
    } else if (zone == HitZone::NextMonth) {
        shiftMonth(1);
    } else if (zone == HitZone::TodayButton) {
        goToToday();
    } else if (zone == HitZone::Header) {
        const auto now = std::chrono::steady_clock::now();
        if (m_lastHeaderClick.time_since_epoch().count() > 0 &&
            (now - m_lastHeaderClick) < std::chrono::milliseconds(400)) {
            goToToday();
            m_lastHeaderClick = {};
        } else {
            m_lastHeaderClick = now;
        }
    }
}

void CalendarWidget::paint(ui::Painter &painter)
{
    updateToday();
    const ui::Theme &theme = ui::Theme::current();
    const ui::RectF rect = localRect();
    if (rect.width <= 0 || rect.height <= 0)
        return;

    painter.drawRoundedRect(rect, {kCardRadius, 0, ui::themeCorners()}, cardBg());

    const ui::Color textColor = theme.text;
    const ui::Color mutedColor = ui::Color {textColor.r, textColor.g, textColor.b, uint8_t(textColor.a * 0.55)};
    const ui::Color dimColor = ui::Color {textColor.r, textColor.g, textColor.b, uint8_t(textColor.a * 0.30)};
    const ui::Color hoverBg = theme.darkMode ? ui::Color {255, 255, 255, 28} : ui::Color {0, 0, 0, 20};
    const ui::Color accent = theme.highlight;

    // Navigation buttons < >
    const ui::RectF prev = prevRect();
    if (m_hovered == HitZone::PrevMonth)
        painter.drawRoundedRect(prev, {6, 0, ui::Corners::Circular}, hoverBg);
    paintText(painter, prev, "<", textColor, 14.0, 600, ui::Label::TextAlignment::Center);

    const ui::RectF next = nextRect();
    if (m_hovered == HitZone::NextMonth)
        painter.drawRoundedRect(next, {6, 0, ui::Corners::Circular}, hoverBg);
    paintText(painter, next, ">", textColor, 14.0, 600, ui::Label::TextAlignment::Center);

    // Optional "Today" pill when viewing another month
    const ui::RectF today = todayRect();
    if (today.width > 0) {
        const ui::Color pillBg = m_hovered == HitZone::TodayButton
            ? ui::Color {accent.r, accent.g, accent.b, 220}
            : ui::Color {accent.r, accent.g, accent.b, 48};
        painter.drawRoundedRect(today, {10, 0, ui::Corners::Circular}, pillBg);
        const ui::Color pillText = m_hovered == HitZone::TodayButton ? ui::Color {255, 255, 255, 255} : accent;
        paintText(painter, today, tr("Today"), pillText, 10.5, 600, ui::Label::TextAlignment::Center);
    }

    // Header: Month Year
    const std::string title = base::Locale::system().standaloneMonthName(
            m_month, base::Locale::FormatType::Long) + " " + std::to_string(m_year);
    paintText(painter, headerRect(), title, textColor, 13.5, 700, ui::Label::TextAlignment::Center);

    // Grid metrics
    const double gridWidth = rect.width - kPadding * 2;
    const double colW = gridWidth / 7.0;
    const double weekdayY = kPadding + kHeaderHeight + 4.0;

    for (int col = 0; col < 7; ++col) {
        const ui::RectF cell {kPadding + col * colW, weekdayY, colW, kWeekdayHeight};
        paintText(painter, cell, kWeekdayNames[size_t(col)], mutedColor, 11.0, 600, ui::Label::TextAlignment::Center);
    }

    const int firstWday = firstWeekdayOfMonth(m_year, m_month);
    const int daysCount = daysInMonth(m_year, m_month);
    int prevY = m_year;
    int prevM = m_month - 1;
    if (prevM < 1) {
        prevM = 12;
        --prevY;
    }
    const int prevDays = daysInMonth(prevY, prevM);

    const double gridY = weekdayY + kWeekdayHeight;
    for (int cellIdx = 0; cellIdx < kRows * 7; ++cellIdx) {
        const int row = cellIdx / 7;
        const int col = cellIdx % 7;
        const int dayNum = cellIdx - firstWday + 1;

        const ui::RectF cell {kPadding + col * colW, gridY + row * kCellHeight, colW, kCellHeight};
        if (dayNum < 1) {
            paintText(painter, cell, std::to_string(prevDays + dayNum), dimColor, 11.5, 400, ui::Label::TextAlignment::Center);
        } else if (dayNum > daysCount) {
            paintText(painter, cell, std::to_string(dayNum - daysCount), dimColor, 11.5, 400, ui::Label::TextAlignment::Center);
        } else {
            const bool isToday = (m_year == m_todayYear && m_month == m_todayMonth && dayNum == m_todayDay);
            if (isToday) {
                const double badgeSize = std::min(colW - 4.0, kCellHeight - 2.0);
                const ui::RectF badge {cell.x + (cell.width - badgeSize) / 2.0,
                                       cell.y + (cell.height - badgeSize) / 2.0,
                                       badgeSize, badgeSize};
                painter.drawRoundedRect(badge, {badgeSize / 2.0, 0, ui::Corners::Circular}, accent);
                paintText(painter, cell, std::to_string(dayNum), ui::Color {255, 255, 255, 255}, 11.5, 700,
                                 ui::Label::TextAlignment::Center);
            } else {
                paintText(painter, cell, std::to_string(dayNum), textColor, 11.5, 500, ui::Label::TextAlignment::Center);
            }
        }
    }
}

} // namespace bayu::shell
