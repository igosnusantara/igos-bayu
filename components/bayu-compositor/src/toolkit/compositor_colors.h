// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_TOOLKIT_COMPOSITOR_COLORS_H_
#define BAYU_TOOLKIT_COMPOSITOR_COLORS_H_

#include <cstdint>

#include "ui/color_provider.h"

namespace bayu::toolkit {

// Semantic surface values shared by compositor panels, applet popovers and
// Notification Center. Opacity is solid by default and follows Appearance's
// saved slider value only while Custom glass is selected.
struct BayuSurfaceTokens {
    enum class ColorScheme { Light, Dark };

    ColorScheme colorScheme = ColorScheme::Light;
    bool dark = false;
    bool customGlass = false;
    double glassOpacity = 0.92;
    ui::Color accent;
    ui::Color popoverBg;
    ui::Color popoverBorder;
    ui::Color cardBg;
    ui::Color textPrimary;
    ui::Color textSecondary;
    ui::Color separator;
    ui::Color hoverBg;
    ui::Color activeBg;
    ui::Color innerHighlight;
    double outerRadius = 18.0;
    double innerRadius = 12.0;

    double innerRadiusFor(double padding) const { return padding < outerRadius ? outerRadius - padding : 0.0; }

    static BayuSurfaceTokens current();
};

// The colours of the panels the compositor draws, after the toolkit's;
// compositor_colors.cpp gives them for each theme.
enum class CompositorColor : uint16_t {
    SwitcherName = uint16_t(ui::ColorId::ApplicationFirst),

    DockDivider,

    LevelTrackBackground,
    LevelTrackOutline,
    LevelTrackFill,
    LevelTrackKnob,
    LevelTrackKnobShadow,

    ClipboardSurface,
    ClipboardHairline,

    PopoverSurface,
    PopoverBorder,
    SurfaceCard,
    SurfaceTextPrimary,
    SurfaceTextSecondary,
    SurfaceSeparator,

    NotificationSecondaryText,
    NotificationBannerSurface,
    NotificationCentreCard,
    NotificationCentreEmptyText,
};

void addCompositorColors(ui::ColorMixer &mixer, const ui::Theme &theme);

// Added before main by every program that names one of the colours.
[[maybe_unused]] inline const bool compositorColorsAdded = (ui::ColorProvider::addMixer(addCompositorColors), true);

} // namespace bayu::toolkit

#endif // BAYU_TOOLKIT_COMPOSITOR_COLORS_H_
