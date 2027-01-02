// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "toolkit/compositor_colors.h"

#include <algorithm>
#include <cmath>

#include "ui/theme.h"

namespace bayu::toolkit {

namespace {

constexpr ui::Color kWhite = ui::Color::rgb(0xFFFFFF);
constexpr ui::Color kBlack = ui::Color::rgb(0x000000);
// Readable surfaces are the default. The Appearance slider controls alpha
// only after the user explicitly chooses Custom glass.
constexpr double kSolidSurfaceOpacity = 0.92;

} // namespace

BayuSurfaceTokens BayuSurfaceTokens::current()
{
    const ui::Theme &theme = ui::Theme::current();
    const bool dark = theme.darkMode;
    const double opacity = theme.customGlass ? std::clamp(theme.glassOpacity, 0.0, 1.0)
                                             : kSolidSurfaceOpacity;
    const auto softenedAccent = [dark](ui::Color color) {
        if (!dark)
            return color;
        constexpr double amount = 0.12;
        const auto lift = [amount](uint8_t channel) {
            return uint8_t(std::lround(channel + (255 - channel) * amount));
        };
        return ui::Color {lift(color.r), lift(color.g), lift(color.b), color.a};
    };
    const double cardScale = theme.customGlass ? opacity / 0.82 : 1.0;
    BayuSurfaceTokens tokens;
    tokens.colorScheme = dark ? BayuSurfaceTokens::ColorScheme::Dark
                              : BayuSurfaceTokens::ColorScheme::Light;
    tokens.dark = dark;
    tokens.customGlass = theme.customGlass;
    tokens.glassOpacity = opacity;
    tokens.accent = softenedAccent(theme.highlight);
    tokens.popoverBg = (dark ? ui::Color::rgb(0x28282B) : ui::Color::rgb(0xF4F4F6)).withAlpha(opacity);
    tokens.popoverBorder = (dark ? kWhite : kBlack).withAlpha(dark ? 0.14 : 0.15);
    tokens.cardBg = (dark ? kWhite : kBlack).withAlpha(std::clamp((dark ? 0.06 : 0.05) * cardScale, 0.0, 1.0));
    tokens.textPrimary = dark ? ui::Color::rgb(0xF0F0F0) : ui::Color::rgb(0x1A1A1A);
    tokens.textSecondary = dark ? ui::Color::rgb(0xABABB2) : ui::Color::rgb(0x5C5C60);
    tokens.separator = (dark ? kWhite : kBlack).withAlpha(dark ? 0.10 : 0.08);
    tokens.hoverBg = (dark ? kWhite : kBlack).withAlpha(dark ? 0.11 : 0.08);
    tokens.activeBg = (dark ? kWhite : kBlack).withAlpha(dark ? 0.18 : 0.14);
    tokens.innerHighlight = kWhite.withAlpha(dark ? 0.12 : 0.45);
    if (theme.customGlass) {
        if (theme.popoverBgOverride)
            tokens.popoverBg = theme.popoverBgOverride->withAlpha(opacity);
        if (theme.hoverBgOverride)
            tokens.hoverBg = *theme.hoverBgOverride;
        if (theme.activeBgOverride)
            tokens.activeBg = *theme.activeBgOverride;
    }
    return tokens;
}

void addCompositorColors(ui::ColorMixer &mixer, const ui::Theme &theme)
{
    const bool dark = theme.darkMode;
    const BayuSurfaceTokens tokens = BayuSurfaceTokens::current();

    mixer[CompositorColor::SwitcherName] = dark ? kWhite.withAlpha(0.92) : kBlack.withAlpha(0.85);

    // Opaque: the dock sets the alpha.
    mixer[CompositorColor::DockDivider] = dark ? kWhite : kBlack;

    mixer[CompositorColor::LevelTrackBackground] = kBlack.withAlpha(dark ? 0.2 : 0.04);
    mixer[CompositorColor::LevelTrackOutline] = kBlack.withAlpha(dark ? 0.3 : 0.08);
    mixer[CompositorColor::LevelTrackFill] = dark ? ui::Color::rgb(0x6C6C72) : kWhite;
    mixer[CompositorColor::LevelTrackKnob] = dark ? ui::Color::rgb(0x7C7C82) : kWhite;
    mixer[CompositorColor::LevelTrackKnobShadow] = kBlack.withAlpha(dark ? 0.35 : 0.18);

    mixer[CompositorColor::ClipboardSurface] = tokens.popoverBg;
    mixer[CompositorColor::ClipboardHairline] = tokens.separator;

    mixer[CompositorColor::PopoverSurface] = tokens.popoverBg;
    mixer[CompositorColor::PopoverBorder] = tokens.popoverBorder;
    mixer[CompositorColor::SurfaceCard] = tokens.cardBg;
    mixer[CompositorColor::SurfaceTextPrimary] = tokens.textPrimary;
    mixer[CompositorColor::SurfaceTextSecondary] = tokens.textSecondary;
    mixer[CompositorColor::SurfaceSeparator] = tokens.separator;

    mixer[CompositorColor::NotificationSecondaryText] = tokens.textSecondary;
    mixer[CompositorColor::NotificationBannerSurface] = tokens.popoverBg;
    mixer[CompositorColor::NotificationCentreCard] = tokens.cardBg;
    mixer[CompositorColor::NotificationCentreEmptyText] = tokens.textSecondary;
}

} // namespace bayu::toolkit
