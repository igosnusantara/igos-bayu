// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/color_provider.h"

namespace bayu::ui {

// Shared semantic colours and geometry for document tab bars.
struct WindowTabBarTokens
{
    Color tabBarBackground;
    Color tabActiveSurface;
    Color tabInactiveSurface;
    Color tabHoverSurface;
    Color tabDividerColor;
    Color tabTextActive;
    Color tabTextInactive;
    Color tabCloseHoverSurface;
    double tabRadius = 10;

    static WindowTabBarTokens current(bool dark, Color text);
};

} // namespace bayu::ui
