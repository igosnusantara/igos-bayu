// SPDX-FileCopyrightText: 2026 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>

#include "ui/label.h"
#include "ui/painter.h"

namespace bayu::shell {

class PaintableLabel : public ui::Label
{
public:
    using ui::Label::Label;
    using ui::Label::paint;
};

// Paints a single line of text into `rect` using bayu::ui::Label so all widgets
// share the exact same fontconfig, theme, weight, and HiDPI rendering path.
inline void paintText(ui::Painter &painter, const ui::RectF &rect, const std::string &text,
                      ui::Color color, double fontSize, int weight,
                      ui::Label::TextAlignment align = ui::Label::TextAlignment::Left)
{
    if (text.empty() || rect.width <= 0 || rect.height <= 0)
        return;
    PaintableLabel label(text);
    label.setFontSize(fontSize);
    label.setWeight(weight);
    label.setColor(color);
    label.setElide(ui::Label::Elide::Right);
    label.setTextAlignment(align);
    label.setGeometry({0, 0, rect.width, rect.height});

    painter.save();
    painter.translate({rect.x, rect.y});
    label.paint(painter);
    painter.restore();
}

} // namespace bayu::shell
