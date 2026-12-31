// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_
#define BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_

#include "base/timer.h"
#include "ui/view.h"

namespace bayu::shell {

// World Clock card showing 3 mini analog clocks (New York, London, Jakarta).
// Each dial adapts light/dark based on that city's local time (06:00-17:59 day,
// 18:00-05:59 night). Updates every second only while active (panel open).
class WorldClockWidget : public ui::View
{
public:
    WorldClockWidget();
    ~WorldClockWidget() override = default;

    // Starts/stops the 1-second hand refresh timer.
    void setActive(bool active);

    double heightForWidth(double width) const override;
    ui::SizeF sizeHint() const override;

protected:
    void paint(ui::Painter &painter) override;

private:
    base::Timer m_timer;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_
