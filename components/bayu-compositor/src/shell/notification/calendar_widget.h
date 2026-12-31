// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_SHELL_NOTIFICATION_CALENDAR_WIDGET_H_
#define BAYU_SHELL_NOTIFICATION_CALENDAR_WIDGET_H_

#include <chrono>
#include <string>

#include "ui/view.h"

namespace bayu::shell {

// Monthly calendar card for Notification Centre.
// Displays a 7-column grid (Su Mo Tu We Th Fr Sa), < Month Year > navigation,
// highlights today with the theme accent color, and returns to the current
// month on double-clicking the header or clicking "Today".
class CalendarWidget : public ui::View
{
public:
    CalendarWidget();
    ~CalendarWidget() override = default;

    double heightForWidth(double width) const override;
    ui::SizeF sizeHint() const override;

    // Resets displayed month/year to the system's current local date.
    void goToToday();

    bool acceptsPointer() const override { return true; }

protected:
    void pointerMove(const ui::PointerEvent &event) override;
    void pointerLeave() override;
    void pointerPress(const ui::PointerEvent &event) override;
    void paint(ui::Painter &painter) override;

private:
    enum class HitZone {
        None,
        PrevMonth,
        NextMonth,
        Header,
        TodayButton,
    };

    void updateToday();
    void shiftMonth(int delta);
    HitZone hitTest(ui::PointF pos) const;
    ui::RectF prevRect() const;
    ui::RectF nextRect() const;
    ui::RectF headerRect() const;
    ui::RectF todayRect() const;

    int m_year = 2026;
    int m_month = 1; // 1..12
    int m_todayYear = 2026;
    int m_todayMonth = 1;
    int m_todayDay = 1;
    HitZone m_hovered = HitZone::None;
    std::chrono::steady_clock::time_point m_lastHeaderClick {};
};

} // namespace bayu::shell

#endif // BAYU_SHELL_NOTIFICATION_CALENDAR_WIDGET_H_
