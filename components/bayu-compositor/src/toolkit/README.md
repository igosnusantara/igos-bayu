# BayuSurfaceTokens

`BayuSurfaceTokens` is the compositor's shared semantic palette for panels,
applets, popovers, and Notification Center. It derives light and dark colors
from the current UI theme. Light, Dark, and Auto use a readable 0.92 surface
opacity; **Custom** applies the saved glass opacity from **Settings → Appearance
→ Panel & Glass**.

## Implementation

The tokens are declared and calculated in `compositor_colors.h` and
`compositor_colors.cpp`. Their current defaults are:

| Token | Light default | Dark default |
| --- | --- | --- |
| `colorScheme` | `ColorScheme::Light` | `ColorScheme::Dark` |
| `customGlass` | false | false |
| `accent` | selected Appearance accent | selected accent, softened 12% toward white |
| `glassOpacity` | 0.92 in solid modes; slider value in Custom | 0.92 in solid modes; slider value in Custom |
| `popoverBg` | `#F4F4F6` at effective opacity | `#28282B` at effective opacity |
| `popoverBorder` | black at 15% | white at 14% |
| `cardBg` | black at 5% | white at 6% |
| `textPrimary` | `#1A1A1A` | `#F0F0F0` |
| `textSecondary` | `#5C5C60` | `#ABABB2` |
| `separator` | black at 8% | white at 10% |
| `hoverBg` / `activeBg` | black at 8% / 14% | white at 11% / 18% |
| `innerHighlight` | white at 45% | white at 12% |
| `outerRadius` | 18 px | 18 px |
| `innerRadius` | 12 px | 12 px |

`innerRadiusFor(padding)` computes `max(0, outerRadius - padding)` for a
container with a different inset.

Custom starts from `Appearance/CustomBase` (`light` or `dark`); with no
surface overrides this is the **Custom default**. The glass slider defaults
to `0.82` in Custom, while solid Light, Dark, and Auto surfaces stay at
`0.92`. Accent color and the Background bar panel switch apply in every mode.

## Use in an applet

Read the values when painting or updating a glass surface; this keeps the
surface aligned with live theme and opacity changes:

```cpp
const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
painter.drawRoundedRect(card, {tokens.innerRadiusFor(6), 0, ui::themeCorners()}, tokens.cardBg);
glass.opacity = float(tokens.glassOpacity);
```

For color-provider backed widgets, use the semantic `CompositorColor` entries
such as `PopoverSurface`, `SurfaceCard`, `SurfaceTextSecondary`, and
`SurfaceSeparator`.

The shared popover material and outer radius are available through
`shell::panel::popoverGlass()` and `shell::panel::popoverRadius()`. A normal
popup can opt in with:

```cpp
window->setBackgroundBlur({0, 0, width, height}, int(panel::popoverRadius()));
```

The compositor's `ShellHost` applies the shared material to toolkit-created
menus and popups and refreshes it when theme or opacity changes. Use the
`panel::panelGlass()` variant for large Control Center and Notification Center
surfaces, which need a stronger blur.

## Connected surfaces

The shared surface tokens/material are used by Control Center and its Network,
Volume, and Battery panels; Notification Center and notification banners;
Dock tooltips; Clipboard; System Stats; Network Speed; OSD; and the screenshot
toolbar. The Dock and Panel use the global glass opacity. The older
`Dock/GlassTint` and `Panel/GlassTint` values still describe tint styling, not
opacity, and are no longer exposed as separate opacity sliders. Calendar,
World Clock, Weather, and notification
cards use the shared card, text, separator, or accent colors. Caffeine has no
separate popover view; its toolkit menus use the shared ShellHost popup material.

## Settings and persistence

The Appearance service stores the slider value as `Appearance/GlassOpacity` in
the user's Bayu services settings (`~/.config/bayu/services.conf`). The slider
default is `0.82`, accepts `0.0` through `1.0`, and its **Reset to Default**
button writes `0.82`. `Appearance/CustomGlass` is a boolean that defaults to
`false`; enabling it selects the slider opacity instead of the solid 0.92
opacity. The service emits `glassOpacityChanged` and `customGlassChanged`, so
theme-aware surfaces repaint or reapply their glass material without relogin.

Optional surface keys are `Appearance/CustomBase`,
`Appearance/PopoverBgOverride`, `Appearance/HoverBgOverride`, and
`Appearance/ActiveBgOverride`. Empty override values clear that override.
Wallpaper state uses `Appearance/WallpaperMode` (`image` or `solid`),
`Appearance/WallpaperPath`, and `Appearance/WallpaperColor`; the existing
`Wallpaper`, `BackgroundType`, and `BackgroundColor` keys remain supported.
The Settings preview shows the current surface states. Preset files, when
created, belong in `~/.config/bayu/presets/<name>.conf`.
