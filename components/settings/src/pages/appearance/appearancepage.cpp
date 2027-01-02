// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <filesystem>
#include <memory>
#include <charconv>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <vector>

#include "base/i18n.h"
#include "base/paths.h"
#include "base/settings.h"
#include "bayu/appearance/appearance.h"
#include "pages/dock/docksettings.h"
#include "ui/color_provider.h"
#include "ui/icon.h"
#include "ui/animation.h"
#include "ui/combo_box.h"
#include "ui/file_chooser.h"
#include "ui/layout.h"
#include "ui/label.h"
#include "ui/cell_layout.h"
#include "ui/segmented_control.h"
#include "ui/text_field.h"
#include "ui/painter.h"
#include "ui/image_view.h"
#include "ui/slider.h"
#include "ui/dialog_window.h"
#include "ui/keys.h"
#include "ui/segmented_control.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/formdialog.h"
#include "widgets/iconbutton.h"
#include "widgets/imageselectionitem.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/picture.h"
#include "widgets/rowicon.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "widgets/standardbutton.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace bayu::ui;
using bayu::appearance::Appearance;
using bayu::i18n::format;
using bayu::i18n::tr;

namespace settings {

namespace {

constexpr std::array<Color, 7> kAccentColors = {accent::blue, accent::red, accent::green, accent::purple,
                                                accent::pink, accent::orange, accent::grey};

static Color parseColor(const std::string& value, Color fallback)
{
    if (value.size() != 7 || value[0] != '#') return fallback;
    uint32_t rgb = 0;
    const auto [end, error] = std::from_chars(value.data() + 1, value.data() + value.size(), rgb, 16);
    return error == std::errc{} && end == value.data() + value.size() ? Color::rgb(rgb) : fallback;
}

static std::string colorHex(Color color)
{
    std::ostringstream out;
    out << '#' << std::uppercase << std::hex << std::setfill('0') << std::setw(2) << int(color.r)
        << std::setw(2) << int(color.g) << std::setw(2) << int(color.b);
    return out.str();
}

// One accent colour: a dot, ringed in its own colour while chosen or pressed.
// The dot is a parallel curve of the ring, so both snap to the same circle
// and the gap is even all round.
class AccentSwatch : public View
{
public:
    explicit AccentSwatch(Color color)
        : m_color(color)
    {
        m_check = addChild<Icon>("check");
    }

    void setChecked(bool checked)
    {
        if (checked == m_checked)
            return;
        m_checked = checked;
        requestLayout();
        requestPaint();
    }

    // The ring sits smallSpacing inside the cell, the dot as much inside the ring.
    SizeF sizeHint() const override
    {
        const double side = 30 + Theme::current().largeSpacing * 2;
        return {side, side};
    }
    bool acceptsPointer() const override { return true; }

    std::function<void()> onClicked;

protected:
    void layout() override
    {
        const Theme& theme = Theme::current();
        const RectF dot = localRect().shrunk(Margins::all(2 * theme.smallSpacing));
        const double size = dot.height * 0.6;
        m_check->setSize(size);
        m_check->setColor(theme.highlightedText);
        m_check->setVisible(m_checked);
        m_check->setGeometry({dot.x + (dot.width - size) / 2, dot.y + (dot.height - size) / 2, size, size});
    }

    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const RectF ring = localRect().shrunk(Margins::all(theme.smallSpacing));
        const RoundedShape circle{ring.width / 2, 0, Corners::Circular};
        if (m_checked || m_pressed)
            painter.drawRoundedRect(ring, circle, Color{0, 0, 0, 0}, 3, m_color.withAlpha(m_pressed ? 0.6 : 0.4));
        painter.drawRoundedRect(ring.shrunk(Margins::all(theme.smallSpacing)),
                                {circle.radius, theme.smallSpacing, Corners::Circular}, m_color);
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (event.button != MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const PointerEvent& event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (localRect().contains(event.position) && onClicked)
            onClicked();
    }

private:
    Color m_color;
    Icon* m_check;
    bool m_checked = false;
    bool m_pressed = false;
};

class ColorSwatch final : public View
{
public:
    explicit ColorSwatch(Color color) : m_color(color) {}
    void setColor(Color color) { m_color = color; requestPaint(); }
    SizeF sizeHint() const override { return {34, 30}; }
    bool acceptsPointer() const override { return true; }
    std::function<void()> onClicked;
protected:
    void paint(Painter& painter) override
    {
        painter.drawRoundedRect(localRect().adjusted(2, 2, -2, -2), {Theme::current().smallRadius}, m_color,
                                1, color(ColorId::Separator));
    }
    void pointerRelease(const PointerEvent& event) override
    {
        if (event.button == MouseButton::Left && localRect().contains(event.position) && onClicked) onClicked();
    }
private:
    Color m_color;
};

static Color hsvColor(double hue, double saturation, double value)
{
    const double chroma = value * saturation;
    const double x = chroma * (1 - std::abs(std::fmod(hue / 60.0, 2.0) - 1));
    const double m = value - chroma;
    double r = 0, g = 0, b = 0;
    if (hue < 60) { r = chroma; g = x; }
    else if (hue < 120) { r = x; g = chroma; }
    else if (hue < 180) { g = chroma; b = x; }
    else if (hue < 240) { g = x; b = chroma; }
    else if (hue < 300) { r = x; b = chroma; }
    else { r = chroma; b = x; }
    return {uint8_t(std::round((r + m) * 255)), uint8_t(std::round((g + m) * 255)),
            uint8_t(std::round((b + m) * 255)), 255};
}

static void colorHsv(Color color, double& hue, double& saturation, double& value)
{
    const double r = color.r / 255.0, g = color.g / 255.0, b = color.b / 255.0;
    const double high = std::max({r, g, b}), low = std::min({r, g, b}), delta = high - low;
    value = high;
    saturation = high == 0 ? 0 : delta / high;
    if (delta == 0) hue = 0;
    else if (high == r) hue = 60 * std::fmod((g - b) / delta, 6.0);
    else if (high == g) hue = 60 * ((b - r) / delta + 2);
    else hue = 60 * ((r - g) / delta + 4);
    if (hue < 0) hue += 360;
}

class ColorPicker2D final : public View
{
public:
    explicit ColorPicker2D(Color color) { setColor(color); }
    void setColor(Color color)
    {
        colorHsv(color, m_hue, m_saturation, m_value);
        requestPaint();
    }
    std::function<void(Color)> onChanged;
    SizeF sizeHint() const override { return {300, 190}; }
    bool acceptsPointer() const override { return true; }
protected:
    void paint(Painter& painter) override
    {
        const RectF square{0, 0, geometry().width, geometry().height - 38};
        const Color hue = hsvColor(m_hue, 1, 1);
        painter.fillRoundedRect(square, 7, LinearGradient{square.topLeft(), {square.right(), square.y}, {{0, Color::rgb(0xFFFFFF)}, {1, hue}}});
        painter.fillRoundedRect(square, 7, LinearGradient::vertical(square, Color{0, 0, 0, 0}, Color::rgb(0x000000)));
        const PointF handle{square.x + m_saturation * square.width, square.y + (1 - m_value) * square.height};
        painter.fillEllipse({handle.x - 7, handle.y - 7, 14, 14}, Color{0, 0, 0, 180});
        painter.fillEllipse({handle.x - 5, handle.y - 5, 10, 10}, hsvColor(m_hue, m_saturation, m_value));
        const RectF hueRect{0, square.bottom() + 12, square.width, 14};
        painter.fillRoundedRect(hueRect, 7, LinearGradient{hueRect.topLeft(), {hueRect.right(), hueRect.y},
            {{0, hsvColor(0,1,1)}, {1.0/6, hsvColor(60,1,1)}, {2.0/6, hsvColor(120,1,1)},
             {3.0/6, hsvColor(180,1,1)}, {4.0/6, hsvColor(240,1,1)}, {5.0/6, hsvColor(300,1,1)}, {1, hsvColor(360,1,1)}}});
        const double x = hueRect.x + m_hue / 360.0 * hueRect.width;
        painter.drawRoundedRect({x - 7, hueRect.y - 3, 14, 20}, {7}, Color::rgb(0xFFFFFF), 2, Color::rgb(0x202024));
    }
    void pointerPress(const PointerEvent& event) override { m_dragging = true; move(event.position); }
    void pointerMove(const PointerEvent& event) override { if (m_dragging) move(event.position); }
    void pointerRelease(const PointerEvent&) override { m_dragging = false; }
private:
    void move(PointF point)
    {
        const double squareHeight = std::max(1.0, geometry().height - 38);
        if (point.y <= squareHeight) {
            m_saturation = std::clamp(point.x / std::max(1.0, geometry().width), 0.0, 1.0);
            m_value = 1 - std::clamp(point.y / squareHeight, 0.0, 1.0);
        } else {
            m_hue = std::clamp(point.x / std::max(1.0, geometry().width), 0.0, 1.0) * 360;
        }
        requestPaint();
        if (onChanged) onChanged(hsvColor(m_hue, m_saturation, m_value));
    }
    double m_hue = 0, m_saturation = 0, m_value = 1;
    bool m_dragging = false;
};

// A frosted pane over a coloured backdrop, as a preview of Custom glass.
class GlassModePreview final : public View
{
public:
    SizeF sizeHint() const override { return {58, 44}; }

protected:
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const RectF bounds = localRect();
        const Color backdrop = theme.darkMode ? Color::rgb(0x35435A) : Color::rgb(0xBED4E7);
        const Color pane = theme.darkMode ? Color{38, 42, 50, 220} : Color{250, 251, 253, 220};
        const Color edge = theme.darkMode ? Color{255, 255, 255, 90} : Color{40, 50, 65, 80};
        painter.drawRoundedRect(bounds, {7, 0, themeCorners()}, backdrop);
        painter.drawRoundedRect({5, 6, bounds.width - 10, bounds.height - 12}, {6, 0, themeCorners()}, pane,
                                1, edge);
        painter.fillRoundedRect({11, 14, bounds.width - 22, 3}, 1.5, theme.highlight.withAlpha(0.75));
        painter.fillRoundedRect({11, 21, bounds.width - 30, 2}, 1, theme.text.withAlpha(0.35));
        painter.fillRoundedRect({11, 27, bounds.width - 26, 2}, 1, theme.text.withAlpha(0.25));
    }
};

class AppearanceDivider final : public View
{
public:
    double heightForWidth(double) const override { return 1; }

protected:
    void paint(Painter& painter) override
    {
        painter.fillRoundedRect({0, 0, geometry().width, geometry().height}, 0, color(ColorId::Separator));
    }
};

class PreviewPopover final : public View
{
public:
protected:
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const bool dark = theme.darkMode;
        Color surface = (dark ? Color::rgb(0x28282B) : Color::rgb(0xF4F4F6)).withAlpha(theme.customGlass ? theme.glassOpacity : .92);
        if (theme.customGlass && theme.popoverBgOverride) surface = theme.popoverBgOverride->withAlpha(theme.glassOpacity);
        const Color hover = theme.customGlass && theme.hoverBgOverride ? *theme.hoverBgOverride :
                            (dark ? Color{255,255,255,28} : Color{0,0,0,20});
        const Color active = theme.customGlass && theme.activeBgOverride ? *theme.activeBgOverride : theme.highlight;
        painter.drawRoundedRect(localRect(), {theme.bigRadius}, surface, 1,
                                (dark ? Color{255,255,255,48} : Color{0,0,0,34}));
        const double buttonW = (geometry().width - 40) / 3;
        painter.fillRoundedRect({14, geometry().height - 32, buttonW, 25}, theme.mediumRadius,
                                dark ? Color{255,255,255,14} : Color{0,0,0,8});
        painter.fillRoundedRect({14 + buttonW + 6, geometry().height - 32, buttonW, 25}, theme.mediumRadius, hover);
        painter.fillRoundedRect({14 + 2 * (buttonW + 6), geometry().height - 32, buttonW, 25}, theme.mediumRadius, active);
    }
};

class SurfaceLivePreview final : public View
{
public:
    explicit SurfaceLivePreview(const Appearance& appearance)
        : m_appearance(appearance)
    {
        m_wallpaper = addChild<ImageView>();
        m_wallpaper->setFillMode(ImageView::FillMode::PreserveAspectCrop);
        m_wallpaper->setCornerRadius(Theme::current().bigRadius);
        m_popover = addChild<PreviewPopover>();
        m_primary = m_popover->addChild<Label>(tr("Primary Text"));
        m_secondary = m_popover->addChild<Label>(tr("Secondary Text"));
        m_normal = m_popover->addChild<Label>(tr("Normal"));
        m_hover = m_popover->addChild<Label>(tr("Hover"));
        m_active = m_popover->addChild<Label>(tr("Active"));
    }
    SizeF sizeHint() const override { return {360, 142}; }
    void refresh()
    {
        m_wallpaper->setSource(m_appearance.backgroundType() == 0 ? m_appearance.wallpaper() : std::string());
        const Theme& theme = Theme::current();
        m_primary->setColor(theme.text);
        m_secondary->setColor(theme.disabledText);
        m_normal->setColor(theme.text);
        m_hover->setColor(theme.text);
        m_active->setColor(theme.highlightedText);
        requestPaint();
        requestLayout();
    }
protected:
    void layout() override
    {
        const RectF r = localRect();
        m_wallpaper->setGeometry({0, 0, r.width, r.height});
        const double pad = 12;
        const double popW = std::min(310.0, std::max(0.0, r.width - 2 * pad));
        const double popH = r.height - 2 * pad;
        m_popover->setGeometry({(r.width - popW) / 2, pad, popW, popH});
        m_primary->setGeometry({14, 10, popW - 28, 20});
        m_secondary->setGeometry({14, 31, popW - 28, 18});
        const double gap = 6;
        const double buttonW = (popW - 28 - 2 * gap) / 3;
        m_normal->setGeometry({14, popH - 32, buttonW, 25});
        m_hover->setGeometry({14 + buttonW + gap, popH - 32, buttonW, 25});
        m_active->setGeometry({14 + (buttonW + gap) * 2, popH - 32, buttonW, 25});
    }
    void paint(Painter& painter) override
    {
        const Theme& theme = Theme::current();
        const bool dark = theme.darkMode;
        const Color base = m_appearance.backgroundType() == 1
                ? parseColor(m_appearance.backgroundColor(), dark ? Color::rgb(0x24252A) : Color::rgb(0xD9E3EF))
                : (dark ? Color::rgb(0x24252A) : Color::rgb(0xD9E3EF));
        const RectF r = localRect();
        if (m_appearance.backgroundType() == 1)
            painter.fillRoundedRect(r, theme.bigRadius, base);
    }
private:
    static Color parseColor(const std::string& value, Color fallback)
    {
        if (value.size() != 7 || value[0] != '#') return fallback;
        uint32_t rgb = 0;
        const auto [end, error] = std::from_chars(value.data() + 1, value.data() + value.size(), rgb, 16);
        return error == std::errc{} && end == value.data() + value.size() ? Color::rgb(rgb) : fallback;
    }
    const Appearance& m_appearance;
    ImageView* m_wallpaper = nullptr;
    PreviewPopover* m_popover = nullptr;
    Label* m_primary = nullptr;
    Label* m_secondary = nullptr;
    Label* m_normal = nullptr;
    Label* m_hover = nullptr;
    Label* m_active = nullptr;
};

static double linearChannel(double value)
{
    value /= 255.0;
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

static double textContrast(Color foreground, Color background)
{
    const auto luminance = [](Color c) {
        return 0.2126 * linearChannel(c.r) + 0.7152 * linearChannel(c.g) + 0.0722 * linearChannel(c.b);
    };
    const double a = luminance(foreground), b = luminance(background);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

// The custom-glass controls live in the Themes card and unfold only while
// Custom is selected. Clipping the contents keeps the controls within the card.
class GlassControls final : public View
{
public:
    GlassControls()
    {
        setLayoutHints({.fillWidth = true});
        setClipsChildren(true);
        m_divider = addChild<AppearanceDivider>();
        m_row = addChild<RowLayout>();
        m_row->setSpacing(metrics::rowSpacing);
        m_slider = m_row->addChild<SliderRow>(tr("Glass effect (Dock, Panel & Popovers)"));
        m_slider->setName("appearance:glass-opacity");
        m_slider->setCaptions(tr("More clear"), tr("More opaque"));
        m_slider->setRange(0, 1);
        IconButton* reset = m_row->addChild<IconButton>("refresh", 20);
        reset->setLayoutHints({.preferredWidth = 30, .preferredHeight = 30});
        reset->onClicked = [this] {
            if (onReset)
                onReset();
        };
        setVisible(false);
    }

    SliderRow* slider() const { return m_slider; }
    std::function<void()> onReset;

    void setExpanded(bool expanded)
    {
        if (expanded == m_expanded)
            return;
        m_expanded = expanded;
        m_reveal = expanded ? 1 : 0;
        setVisible(expanded);
        requestLayout();
    }

    double heightForWidth(double width) const override
    {
        return m_reveal * (metrics::s + 1 + m_row->heightForWidth(width));
    }

protected:
    void layout() override
    {
        const double fullHeight = metrics::s + 1 + m_row->heightForWidth(geometry().width);
        m_divider->setGeometry({0, 0, geometry().width, 1});
        m_row->setGeometry({0, metrics::s + 1, geometry().width, fullHeight - metrics::s - 1});
    }

private:
    AppearanceDivider* m_divider = nullptr;
    RowLayout* m_row = nullptr;
    SliderRow* m_slider = nullptr;
    double m_reveal = 0;
    bool m_expanded = false;
};

class AppearancePage : public Page
{
public:
    explicit AppearancePage(SettingsWindow& window)
        : Page(window, tr("Appearance"))
    {
        Icon::registerGlyph("color-wheel", R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="currentColor" d="M12 2a10 10 0 1 0 0 20h1.2a2.8 2.8 0 0 0 1.5-5.2 1 1 0 0 1 .6-1.8H18a4 4 0 0 0 4-4A9 9 0 0 0 12 2Zm-5 11a1.7 1.7 0 1 1 0-3.4 1.7 1.7 0 0 1 0 3.4Zm3-5a1.7 1.7 0 1 1 0-3.4 1.7 1.7 0 0 1 0 3.4Zm5 0a1.7 1.7 0 1 1 0-3.4 1.7 1.7 0 0 1 0 3.4Zm3 5a1.7 1.7 0 1 1 0-3.4 1.7 1.7 0 0 1 0 3.4Z"/></svg>)");
        Section* desktop = content()->addChild<Section>(tr("Desktop layout"));
        Card* layouts = desktop->addChild<Card>();
        RowLayout* layoutTiles = layouts->addChild<RowLayout>();
        layoutTiles->setSpacing(metrics::tileSpacing);
        const char* const layoutNames[] = {tr("Dock"), tr("Panel")};
        const char* const layoutPictures[] = {"images/layout_dock.svg", "images/layout_panel.svg"};
        for (int i = 0; i < 2; ++i) {
            ImageSelectionItem* tile = layoutTiles->addChild<ImageSelectionItem>(dataPath(layoutPictures[i]),
                                                                                 layoutNames[i], SizeF{80, 80});
            tile->onClicked = [this, i] {
                m_dockSettings.setLayout(i);
                updateDesktopLayout();
            };
            m_layouts.push_back(tile);
        }
        Footnote* desktopNote = layoutTiles->addChild<Footnote>(tr("Takes effect right away."));
        desktopNote->setLayoutHints({.fillWidth = true});

        layouts->addChild<AppearanceDivider>();
        SwitchRow* panelBackground = layouts->addChild<SwitchRow>(tr("Background bar panel"));
        panelBackground->setName("panel:background");
        panelBackground->setChecked(m_dockSettings.panelBackgroundEnabled());
        panelBackground->onToggled = [this](bool checked) {
            m_dockSettings.setPanelBackgroundEnabled(checked);
        };

        Section* modes = content()->addChild<Section>(tr("Themes"));
        Card* modeCard = modes->addChild<Card>();
        RowLayout* tiles = modeCard->addChild<RowLayout>();
        tiles->setSpacing(metrics::tileSpacing);
        // Four choices fit on the page at its minimum window width.
        const SizeF preview{82, 64};
        m_light = tiles->addChild<ImageSelectionItem>(dataPath("images/light_mode.svg"), tr("Light"), preview);
        m_light->onClicked = [this] { chooseDarkMode(false); };
        m_dark = tiles->addChild<ImageSelectionItem>(dataPath("images/dark_mode.svg"), tr("Dark"), preview);
        m_dark->onClicked = [this] { chooseDarkMode(true); };
        m_auto = tiles->addChild<ImageSelectionItem>(dataPath("images/auto_mode.svg"), tr("Auto"), preview);
        m_auto->onClicked = [this] {
            m_appearance.setCustomGlass(false);
            m_appearance.setDarkModeSchedule(Appearance::SunsetToSunrise);
        };
        m_customGlass = tiles->addChild<ImageSelectionItem>(std::make_unique<GlassModePreview>(), tr("Custom"),
                                                            preview);
        m_customGlass->onClicked = [this] { m_appearance.setCustomGlass(true); };
        m_glassControls = modeCard->addChild<GlassControls>();
        m_glassControls->slider()->setValue(m_appearance.glassOpacity());
        m_glassControls->slider()->onMoved = [this](double value) {
            m_appearance.setGlassOpacity(value);
            m_glassControls->slider()->setValue(value);
        };
        m_glassControls->onReset = [this] { m_appearance.setGlassOpacity(0.82); };

        Card* liveCard = modes->addChild<Card>();
        liveCard->addChild<Label>(tr("Live Preview"));
        m_livePreview = liveCard->addChild<SurfaceLivePreview>(m_appearance);
        m_livePreview->setLayoutHints({.fillWidth = true});
        m_contrastWarning = liveCard->addChild<Label>(tr("Contrast is below 4.5:1 for primary text."));
        m_contrastWarning->setVisible(false);

        Card* customCard = modes->addChild<Card>();
        RowLayout* customActions = customCard->addChild<RowLayout>();
        m_customize = customActions->addChild<Label>(tr("Customize from Current"));
        m_customize->setLayoutHints({.fillWidth = true});
        IconButton* clone = customActions->addChild<IconButton>("edit", 20);
        clone->onClicked = [this] {
            m_appearance.setCustomBase(m_appearance.darkMode() ? "dark" : "light");
            m_appearance.setCustomGlass(true);
        };
        const auto addOverride = [this, customCard](const char* title, const char* key) {
            RowLayout* row = customCard->addChild<RowLayout>();
            row->setSpacing(metrics::rowSpacing);
            Label* label = row->addChild<Label>(tr(title));
            label->setLayoutHints({.fillWidth = true});
            IconButton* picker = row->addChild<IconButton>("color-wheel", 20);
            picker->onClicked = [this, key] { open2DColorPicker(key); };
            ColorSwatch* swatch = row->addChild<ColorSwatch>(effectiveSurface(key));
            swatch->onClicked = [this, key, swatch] { openColorPicker(key, swatch); };
            TextField* field = row->addChild<TextField>(m_appearance.surfaceOverride(key));
            field->setPlaceholder("#RRGGBB");
            field->setMaximumLength(7);
            field->onTextChanged = [this, field, key, swatch] {
                const Color parsed = parseColor(field->text(), Color{0, 0, 0, 0});
                if (parsed.a == 0) return;
                m_appearance.setSurfaceOverride(key, colorHex(parsed));
                swatch->setColor(parsed);
                if (m_pickerKey == key) {
                    m_pickerColor = parsed;
                    if (m_2dPicker) m_2dPicker->setColor(parsed);
                    syncPickerSliders();
                }
            };
            IconButton* reset = row->addChild<IconButton>("refresh", 18);
            reset->onClicked = [this, field, key, swatch] {
                field->setText({});
                m_appearance.setSurfaceOverride(key, {});
                swatch->setColor(effectiveSurface(key));
                if (m_pickerKey == key) {
                    m_pickerColor = effectiveSurface(key);
                    if (m_2dPicker) m_2dPicker->setColor(m_pickerColor);
                    syncPickerSliders();
                }
            };
            m_overrideFields.push_back(field);
            m_overrideSwatches.push_back(swatch);
            m_overrideKeys.emplace_back(key);
        };
        addOverride("Popover background", "PopoverBgOverride");
        addOverride("Hover color", "HoverBgOverride");
        addOverride("Active color", "ActiveBgOverride");

        Card* wallpaperCard = modes->addChild<Card>();
        wallpaperCard->addChild<Label>(tr("Wallpaper"));
        RowLayout* wallpaperModeRow = wallpaperCard->addChild<RowLayout>();
        wallpaperModeRow->addChild<Label>(tr("Mode"));
        m_wallpaperMode = wallpaperModeRow->addChild<ComboBox>(std::vector<std::string>{tr("Image"), tr("Solid Color")});
        m_wallpaperMode->setLayoutHints({.fillWidth = true});
        m_wallpaperMode->setCurrentIndex(m_appearance.backgroundType() == 1 ? 1 : 0);
        m_wallpaperMode->onActivated = [this](int index) {
            m_appearance.setBackgroundType(index == 1 ? 1 : 0);
            m_wallpaperSwatch->setVisible(index == 1);
            m_wallpaperColor->setVisible(index == 1);
            m_chooseWallpaper->setVisible(index == 0);
        };
        RowLayout* wallpaperColorRow = wallpaperCard->addChild<RowLayout>();
        m_wallpaperSwatch = wallpaperColorRow->addChild<ColorSwatch>(parseColor(m_appearance.backgroundColor(), themeFallback()));
        m_wallpaperSwatch->onClicked = [this] { openColorPicker("WallpaperColor", m_wallpaperSwatch); };
        m_wallpaperSwatch->setVisible(m_appearance.backgroundType() == 1);
        m_wallpaperColor = wallpaperColorRow->addChild<TextField>(m_appearance.backgroundColor());
        m_wallpaperColor->setPlaceholder("#RRGGBB");
        m_wallpaperColor->setMaximumLength(7);
        m_wallpaperColor->setVisible(m_appearance.backgroundType() == 1);
        m_wallpaperColor->onTextChanged = [this] {
            m_appearance.setBackgroundColor(m_wallpaperColor->text());
            m_wallpaperSwatch->setColor(parseColor(m_wallpaperColor->text(), themeFallback()));
        };
        m_chooseWallpaper = wallpaperCard->addChild<IconButton>("folder", 20);
        m_chooseWallpaper->setVisible(m_appearance.backgroundType() != 1);
        m_chooseWallpaper->onClicked = [this, &window] {
            m_wallpaperChooser = std::make_unique<FileChooser>(&window.window());
            m_wallpaperChooser->setTitle(tr("Choose wallpaper"));
            m_wallpaperChooser->setFilters({FileChooser::Filter{"Images", {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.svg"}, {}}});
            m_wallpaperChooser->onAccepted = [this](const std::vector<std::string>& paths, const std::string&) {
                if (!paths.empty()) { m_appearance.setWallpaper(paths.front()); m_appearance.setBackgroundType(0); }
                m_wallpaperChooser.reset();
            };
            m_wallpaperChooser->open();
        };

        Card* presets = modes->addChild<Card>();
        presets->addChild<Label>(tr("Presets"));
        m_presets = presets->addChild<ComboBox>();
        m_presets->setLayoutHints({.fillWidth = true});
        m_presets->onActivated = [this](int) { updatePresetButtons(); };
        RowLayout* presetButtons = presets->addChild<RowLayout>();
        presetButtons->setSpacing(metrics::rowSpacing);
        StandardButton* savePreset = presetButtons->addChild<StandardButton>(tr("Save As..."));
        savePreset->onClicked = [this] { showPresetNameDialog(false); };
        m_savePreset = presetButtons->addChild<StandardButton>(tr("Save"));
        m_savePreset->onClicked = [this] {
            const std::string name = selectedPreset();
            if (!name.empty()) snapshotPreset(name);
        };
        m_loadPreset = presetButtons->addChild<StandardButton>(tr("Load"));
        m_loadPreset->onClicked = [this] { loadSelectedPreset(); };
        m_renamePreset = presetButtons->addChild<StandardButton>(tr("Rename"));
        m_renamePreset->onClicked = [this] { showPresetNameDialog(true); };
        m_deletePreset = presetButtons->addChild<StandardButton>(tr("Delete"));
        m_deletePreset->onClicked = [this] { deleteSelectedPreset(); };
        refreshPresets();

        Section* accents = content()->addChild<Section>(tr("Accent color"));
        Card* accentCard = accents->addChild<Card>();
        Row* swatches = accentCard->addChild<Row>();
        // The ring sits smallSpacing inside its cell; it, like a preview's
        // selection ring, starts on the text column.
        LayoutHints swatchHints{.fillWidth = true};
        swatchHints.margins.left = -Theme::current().smallSpacing;
        swatches->setLayoutHints(swatchHints);
        for (size_t i = 0; i < kAccentColors.size(); ++i) {
            AccentSwatch* swatch = swatches->addChild<AccentSwatch>(kAccentColors[i]);
            swatch->onClicked = [this, i] { m_appearance.setAccentColor(int(i)); };
            m_swatches.push_back(swatch);
        }

        Card* links = content()->addChild<Card>(Card::Style::List);
        const std::array<std::tuple<const char*, const char*, Color, const char*>, 3> pages = {
                std::tuple{tr("Fonts"), "fonts.svg", Color::rgb(0xFE8433), "fonts"},
                {tr("Icon Theme"), "icontheme.svg", Color::rgb(0x2EC347), "icontheme"},
                {tr("Cursor Style"), "cursor.svg", Color::rgb(0x3385FF), "cursortheme"}};
        for (const auto& [title, icon, tint, id] : pages) {
            NavigationItem* item = links->addChild<NavigationItem>(title);
            item->setLeading<RowIcon>(icon, tint);
            const std::string page = id;
            item->onClicked = [&window, page] { window.pushPage(page); };
        }

        Section* advanced = content()->addChild<Section>(tr("Advanced settings"));
        Card* advancedLinks = advanced->addChild<Card>(Card::Style::List);
        NavigationItem* panelSettings = advancedLinks->addChild<NavigationItem>(tr("Panel Settings"));
        panelSettings->onClicked = [&window] { window.pushPage("panelsettings"); };
        NavigationItem* dockSettings = advancedLinks->addChild<NavigationItem>(tr("Dock Settings"));
        dockSettings->onClicked = [&window] { window.pushPage("docksettings"); };
        NavigationItem* applets = advancedLinks->addChild<NavigationItem>(tr("Applets"));
        applets->setValue(format(tr("{count} enabled"),
                                 {{"count", std::to_string(enabledAppletCount())}}));
        applets->onClicked = [&window] { window.pushPage("applets"); };
        NavigationItem* hotCorners = advancedLinks->addChild<NavigationItem>(tr("Hot Corners"));
        hotCorners->onClicked = [&window] { window.pushPage("hotcorners"); };
        NavigationItem* tiling = advancedLinks->addChild<NavigationItem>(tr("Tiling"));
        tiling->onClicked = [&window] { window.pushPage("tiling"); };

        m_subscription = m_appearance.changed.connect([this] {
            update();
            if (m_glassControls && !m_glassControls->slider()->isPressed())
                m_glassControls->slider()->setValue(m_appearance.glassOpacity());
            for (size_t i = 0; i < m_overrideFields.size(); ++i) {
                const std::string value = m_appearance.surfaceOverride(m_overrideKeys[i]);
                if (m_overrideFields[i]->text() != value) m_overrideFields[i]->setText(value);
                m_overrideSwatches[i]->setColor(parseColor(value, effectiveSurface(m_overrideKeys[i])));
            }
            if (m_wallpaperSwatch) m_wallpaperSwatch->setColor(parseColor(m_appearance.backgroundColor(), themeFallback()));
            if (m_livePreview) m_livePreview->refresh();
        });
        updateDesktopLayout();
        update();
    }

protected:
    void layout() override
    {
        // The theme follows the service too; its colours decide the checks.
        update();
        Page::layout();
    }

private:
    void updateDesktopLayout()
    {
        for (size_t i = 0; i < m_layouts.size(); ++i)
            m_layouts[i]->setChecked(m_dockSettings.layout() == int(i));
    }

    int enabledAppletCount() const
    {
        constexpr std::array<const char*, 4> ids = {"system-stats", "network-speed", "clipboard", "caffeine"};
        return int(std::count_if(ids.begin(), ids.end(), [this](const char* id) {
            return m_dockSettings.appletEnabled(id);
        }));
    }

    bool autoDarkMode() const { return m_appearance.darkModeSchedule() == Appearance::SunsetToSunrise; }

    void chooseDarkMode(bool dark)
    {
        m_appearance.setCustomGlass(false);
        m_appearance.setDarkModeSchedule(Appearance::Never);
        m_appearance.setDarkMode(dark);
    }

    std::filesystem::path presetDirectory() const
    {
        return std::filesystem::path(bayu::base::paths::bayuConfig("services")).parent_path() / "presets";
    }

    std::string selectedPreset() const
    {
        const int index = m_presets ? m_presets->currentIndex() : -1;
        return index >= 3 && size_t(index - 3) < m_userPresetNames.size()
                ? m_userPresetNames[size_t(index - 3)] : std::string();
    }

    int selectedBuiltIn() const
    {
        const int index = m_presets ? m_presets->currentIndex() : -1;
        return index >= 0 && index < 3 ? index : -1;
    }

    static std::string safePresetName(const std::string& input)
    {
        std::string name;
        for (unsigned char ch : input) {
            if (std::isalnum(ch) || ch == '-' || ch == '_') name += char(ch);
            else if (ch == ' ' || ch == '.') name += '-';
            if (name.size() == 64) break;
        }
        while (!name.empty() && name.back() == '-') name.pop_back();
        return name;
    }

    void refreshPresets(const std::string& select = {})
    {
        std::error_code error;
        const auto directory = presetDirectory();
        std::filesystem::create_directories(directory, error);
        std::vector<std::string> names;
        if (!error) {
            for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
                if (error) break;
                if (entry.is_regular_file() && entry.path().extension() == ".conf")
                    names.push_back(entry.path().stem().string());
            }
        }
        std::sort(names.begin(), names.end());
        std::vector<std::string> items = {tr("Dark"), tr("Light"), tr("Custom")};
        m_userPresetNames = names;
        for (const std::string& name : names) {
            const bool conflicts = name == "Dark" || name == "Light" || name == "Custom";
            items.push_back(conflicts ? name + tr(" (saved)") : name);
        }
        m_presets->setItems(std::move(items));
        std::string active = select;
        if (active.empty()) active = bayu::base::Settings(bayu::base::paths::bayuConfig("services"))
                                        .stringValue("Appearance/ActivePreset");
        const auto found = std::find(names.begin(), names.end(), active);
        if (active == "builtin:Dark") {
            m_presets->setCurrentIndex(0);
        } else if (active == "builtin:Light") {
            m_presets->setCurrentIndex(1);
        } else if (active == "builtin:Custom") {
            m_presets->setCurrentIndex(2);
        } else if (found != names.end()) {
            m_presets->setCurrentIndex(3 + int(found - names.begin()));
        } else {
            m_presets->setCurrentIndex(m_appearance.customGlass() ? 2 : m_appearance.darkMode() ? 0 : 1);
        }
        updatePresetButtons();
    }

    void updatePresetButtons()
    {
        const bool selected = m_presets && m_presets->currentIndex() >= 0;
        const bool userPreset = selected && selectedBuiltIn() < 0;
        if (m_savePreset) m_savePreset->setEnabled(userPreset);
        if (m_loadPreset) m_loadPreset->setEnabled(selected);
        if (m_renamePreset) m_renamePreset->setEnabled(userPreset);
        if (m_deletePreset) m_deletePreset->setEnabled(userPreset);
    }

    void snapshotPreset(const std::string& name)
    {
        std::error_code error;
        std::filesystem::create_directories(presetDirectory(), error);
        bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
        bayu::base::Settings preset((presetDirectory() / (name + ".conf")).string());
        const auto copyBool = [&](const char* key) { preset.setValue(key, current.boolValue(key)); };
        const auto copyInt = [&](const char* key) { preset.setValue(key, current.intValue(key)); };
        const auto copyDouble = [&](const char* key, double fallback) { preset.setValue(key, current.doubleValue(key, fallback)); };
        const auto copyString = [&](const char* key) { preset.setValue(key, current.stringValue(key)); };
        copyBool("Appearance/DarkMode"); copyInt("Appearance/DarkModeSchedule");
        copyBool("Appearance/CustomGlass"); copyString("Appearance/CustomBase");
        copyDouble("Appearance/GlassOpacity", 0.82); copyInt("Appearance/AccentColor");
        copyString("Appearance/PopoverBgOverride"); copyString("Appearance/HoverBgOverride");
        copyString("Appearance/ActiveBgOverride"); copyString("Appearance/WallpaperMode");
        copyString("Appearance/WallpaperPath"); copyString("Appearance/WallpaperColor");
        preset.sync();
        current.setValue("Appearance/ActivePreset", name);
        current.sync();
        refreshPresets(name);
    }

    void showPresetNameDialog(bool rename)
    {
        const std::string oldName = selectedPreset();
        if (rename && oldName.empty()) return;
        m_presetNameDialog = std::make_unique<FormDialog>(settingsWindow(),
                rename ? tr("Rename preset") : tr("Save preset"), 360);
        m_presetNameField = m_presetNameDialog->content()->addChild<TextField>(rename ? oldName : std::string());
        m_presetNameField->setPlaceholder(tr("Preset name"));
        m_presetNameField->setMaximumLength(96);
        RowLayout* actions = m_presetNameDialog->addButtonRow();
        DialogButton* cancel = actions->addChild<DialogButton>(tr("Cancel"));
        cancel->onClicked = [this] { if (m_presetNameDialog) m_presetNameDialog->close(); };
        DialogButton* save = actions->addChild<DialogButton>(rename ? tr("Rename") : tr("Save"), true);
        save->onClicked = [this, rename, oldName] {
            const std::string name = safePresetName(m_presetNameField->text());
            if (name.empty()) return;
            const auto target = presetDirectory() / (name + ".conf");
            if (rename) {
                const auto source = presetDirectory() / (oldName + ".conf");
                std::error_code error;
                if (name != oldName && std::filesystem::exists(target)) {
                    m_confirmDialog = std::make_unique<ConfirmDialog>(&settingsWindow().window(), tr("Overwrite preset?"), name);
                    m_confirmDialog->onAccepted = [this, source, target, oldName, name] {
                        std::error_code renameError;
                        std::filesystem::rename(source, target, renameError);
                        if (!renameError) {
                            bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
                            if (current.stringValue("Appearance/ActivePreset") == oldName) {
                                current.setValue("Appearance/ActivePreset", name); current.sync();
                            }
                            refreshPresets(name);
                        }
                    };
                    m_confirmDialog->show();
                } else if (name != oldName) {
                    std::filesystem::rename(source, target, error);
                    if (!error) {
                        bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
                        if (current.stringValue("Appearance/ActivePreset") == oldName) {
                            current.setValue("Appearance/ActivePreset", name); current.sync();
                        }
                        refreshPresets(name);
                    }
                }
            } else if (std::filesystem::exists(target)) {
                m_confirmDialog = std::make_unique<ConfirmDialog>(&settingsWindow().window(), tr("Overwrite preset?"), name);
                m_confirmDialog->onAccepted = [this, name] { snapshotPreset(name); };
                m_confirmDialog->show();
            } else snapshotPreset(name);
            if (m_presetNameDialog) m_presetNameDialog->close();
        };
        m_presetNameDialog->show();
    }

    void loadSelectedPreset()
    {
        const int builtIn = selectedBuiltIn();
        if (builtIn >= 0) {
            const std::array<const char*, 3> names = {"builtin:Dark", "builtin:Light", "builtin:Custom"};
            m_appearance.setDarkModeSchedule(Appearance::Never);
            if (builtIn == 0 || builtIn == 1) {
                m_appearance.setCustomGlass(false);
                m_appearance.setCustomBase(builtIn == 0 ? "dark" : "light");
                m_appearance.setDarkMode(builtIn == 0);
            } else {
                m_appearance.setCustomBase(m_appearance.darkMode() ? "dark" : "light");
                m_appearance.setCustomGlass(true);
            }
            bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
            current.setValue("Appearance/ActivePreset", names[size_t(builtIn)]);
            current.sync();
            return;
        }
        const std::string name = selectedPreset();
        if (name.empty()) return;
        bayu::base::Settings preset((presetDirectory() / (name + ".conf")).string());
        m_appearance.setDarkModeSchedule(int(preset.intValue("Appearance/DarkModeSchedule", 0)));
        if (preset.intValue("Appearance/DarkModeSchedule", 0) == 0)
            m_appearance.setDarkMode(preset.boolValue("Appearance/DarkMode", false));
        m_appearance.setCustomBase(preset.stringValue("Appearance/CustomBase", "dark"));
        m_appearance.setCustomGlass(preset.boolValue("Appearance/CustomGlass", false));
        m_appearance.setGlassOpacity(preset.doubleValue("Appearance/GlassOpacity", 0.82));
        m_appearance.setAccentColor(int(preset.intValue("Appearance/AccentColor", 0)));
        for (const std::string key : {"PopoverBgOverride", "HoverBgOverride", "ActiveBgOverride"})
            m_appearance.setSurfaceOverride(key, preset.stringValue("Appearance/" + key));
        const std::string wallpaper = preset.stringValue("Appearance/WallpaperPath");
        if (!wallpaper.empty()) m_appearance.setWallpaper(wallpaper);
        m_appearance.setBackgroundColor(preset.stringValue("Appearance/WallpaperColor", colorHex(themeFallback())));
        m_appearance.setBackgroundType(preset.stringValue("Appearance/WallpaperMode") == "solid" ? 1 : 0);
        bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
        current.setValue("Appearance/ActivePreset", name); current.sync();
    }

    void deleteSelectedPreset()
    {
        const std::string name = selectedPreset();
        if (name.empty()) return;
        m_confirmDialog = std::make_unique<ConfirmDialog>(&settingsWindow().window(), tr("Delete preset?"), name);
        m_confirmDialog->setDestructive(true);
        m_confirmDialog->onAccepted = [this, name] {
            std::error_code error;
            std::filesystem::remove(presetDirectory() / (name + ".conf"), error);
            bayu::base::Settings current(bayu::base::paths::bayuConfig("services"));
            if (current.stringValue("Appearance/ActivePreset") == name) {
                current.remove("Appearance/ActivePreset"); current.sync();
            }
            refreshPresets();
        };
        m_confirmDialog->show();
    }

    Color themeFallback() const
    {
        return Theme::current().darkMode ? Color::rgb(0x28282B) : Color::rgb(0xF4F4F6);
    }

    Color effectiveSurface(const std::string& key) const
    {
        const Theme& theme = Theme::current();
        if (key == "PopoverBgOverride") return theme.popoverBgOverride.value_or(themeFallback());
        if (key == "HoverBgOverride") return theme.hoverBgOverride.value_or(theme.darkMode ? Color{255,255,255,28} : Color{0,0,0,20});
        return theme.activeBgOverride.value_or(theme.highlight);
    }

    void openColorPicker(const std::string& key, ColorSwatch* swatch)
    {
        if (m_colorDialog) m_colorDialog->close();
        if (m_2dColorDialog) m_2dColorDialog->close();
        m_2dPicker = nullptr;
        m_2dPreviewSwatch = nullptr;
        m_pickerKey = key;
        m_pickerSwatch = swatch;
        std::string value;
        if (key == "WallpaperColor") value = m_appearance.backgroundColor();
        else value = m_appearance.surfaceOverride(key);
        m_pickerColor = parseColor(value, key == "WallpaperColor" ? themeFallback() : effectiveSurface(key));

        m_colorDialog = std::make_unique<FormDialog>(settingsWindow(), tr("Choose color"), 390);
        for (int i = 0; i < 3; ++i) {
            RowLayout* row = m_colorDialog->content()->addChild<RowLayout>();
            row->setSpacing(metrics::rowSpacing);
            row->addChild<Label>(tr(i == 0 ? "Red" : i == 1 ? "Green" : "Blue"));
            Slider* slider = row->addChild<Slider>();
            slider->setLayoutHints({.fillWidth = true});
            slider->setRange(0, 255);
            m_pickerSliders[size_t(i)] = slider;
            slider->onMoved = [this, i](double value) {
                uint8_t* channel = i == 0 ? &m_pickerColor.r : i == 1 ? &m_pickerColor.g : &m_pickerColor.b;
                *channel = uint8_t(std::round(value));
                applyPickerColor();
            };
        }
        RowLayout* hexRow = m_colorDialog->content()->addChild<RowLayout>();
        hexRow->addChild<Label>(tr("Hex"));
        m_pickerHex = hexRow->addChild<TextField>();
        m_pickerHex->setMaximumLength(7);
        m_pickerHex->onTextChanged = [this] {
            const Color parsed = parseColor(m_pickerHex->text(), Color{0,0,0,0});
            if (parsed.a == 0) return;
            m_pickerColor = parsed;
            syncPickerSliders();
            applyPickerColor(false);
        };
        RowLayout* quick = m_colorDialog->content()->addChild<RowLayout>();
        Label* lightLabel = quick->addChild<Label>(tr("Light"));
        ColorSwatch* light = quick->addChild<ColorSwatch>(Color::rgb(0xF4F4F6));
        light->onClicked = [this] { m_pickerColor = Color::rgb(0xF4F4F6); applyPickerColor(); };
        Label* darkLabel = quick->addChild<Label>(tr("Dark"));
        ColorSwatch* dark = quick->addChild<ColorSwatch>(Color::rgb(0x28282B));
        dark->onClicked = [this] { m_pickerColor = Color::rgb(0x28282B); applyPickerColor(); };
        lightLabel->setLayoutHints({.margins = {metrics::xs, 0, 0, 0}});
        darkLabel->setLayoutHints({.margins = {metrics::xs, 0, 0, 0}});
        DialogButton* done = m_colorDialog->addButtonRow()->addChild<DialogButton>(tr("Done"), true);
        done->onClicked = [this] { if (m_colorDialog) m_colorDialog->close(); };
        m_colorDialog->show();
        syncPickerSliders();
        applyPickerColor();
    }

    void open2DColorPicker(const std::string& key)
    {
        if (m_colorDialog) m_colorDialog->close();
        if (m_2dColorDialog) m_2dColorDialog->close();
        m_pickerKey = key;
        m_pickerSwatch = nullptr;
        const std::string value = key == "WallpaperColor" ? m_appearance.backgroundColor() : m_appearance.surfaceOverride(key);
        m_pickerColor = parseColor(value, key == "WallpaperColor" ? themeFallback() : effectiveSurface(key));
        m_2dColorDialog = std::make_unique<FormDialog>(settingsWindow(), tr("Choose color"), 340);
        m_2dPicker = m_2dColorDialog->content()->addChild<ColorPicker2D>(m_pickerColor);
        m_2dPicker->onChanged = [this](Color color) {
            m_pickerColor = color;
            applyPickerColor();
        };
        RowLayout* quickRow = m_2dColorDialog->content()->addChild<RowLayout>();
        for (uint32_t rgb : {0xF4F4F6u, 0xD8D8DCu, 0x88888Eu, 0x28282Bu, 0xE74C3Cu, 0xF39C12u,
                             0x2ECC71u, 0x3498DBu, 0x9B59B6u}) {
            ColorSwatch* quick = quickRow->addChild<ColorSwatch>(Color::rgb(rgb));
            quick->onClicked = [this, rgb] {
                m_pickerColor = Color::rgb(rgb);
                if (m_2dPicker) m_2dPicker->setColor(m_pickerColor);
                applyPickerColor();
            };
        }
        RowLayout* preview = m_2dColorDialog->content()->addChild<RowLayout>();
        preview->addChild<Label>(tr("Preview"));
        m_2dPreviewSwatch = preview->addChild<ColorSwatch>(m_pickerColor);
        DialogButton* done = m_2dColorDialog->addButtonRow()->addChild<DialogButton>(tr("Done"), true);
        done->onClicked = [this] { if (m_2dColorDialog) m_2dColorDialog->close(); };
        m_2dColorDialog->show();
    }

    void syncPickerSliders()
    {
        const uint8_t channels[] = {m_pickerColor.r, m_pickerColor.g, m_pickerColor.b};
        for (size_t i = 0; i < m_pickerSliders.size(); ++i)
            if (m_pickerSliders[i]) m_pickerSliders[i]->setValue(channels[i]);
        if (m_pickerHex && m_pickerHex->text() != colorHex(m_pickerColor))
            m_pickerHex->setText(colorHex(m_pickerColor));
        if (m_2dPicker) m_2dPicker->setColor(m_pickerColor);
    }

    void applyPickerColor(bool sync = true)
    {
        const std::string hex = colorHex(m_pickerColor);
        if (m_pickerKey == "WallpaperColor") {
            if (m_wallpaperColor->text() != hex) m_wallpaperColor->setText(hex);
            m_appearance.setBackgroundColor(hex);
        } else {
            for (size_t i = 0; i < m_overrideFields.size(); ++i) {
                if (m_overrideKeys[i] == m_pickerKey) {
                    if (m_overrideFields[i]->text() != hex) m_overrideFields[i]->setText(hex);
                    m_appearance.setSurfaceOverride(m_pickerKey, hex);
                    break;
                }
            }
        }
        if (m_pickerSwatch) m_pickerSwatch->setColor(m_pickerColor);
        if (m_2dPreviewSwatch) m_2dPreviewSwatch->setColor(m_pickerColor);
        if (m_pickerKey != "WallpaperColor") {
            for (size_t i = 0; i < m_overrideKeys.size(); ++i) {
                if (m_overrideKeys[i] == m_pickerKey) {
                    if (m_overrideFields[i]->text() != hex) m_overrideFields[i]->setText(hex);
                    m_overrideSwatches[i]->setColor(m_pickerColor);
                    break;
                }
            }
        }
        if (sync) syncPickerSliders();
        if (m_livePreview) m_livePreview->requestPaint();
    }

    void update()
    {
        const Theme& theme = Theme::current();
        const bool automatic = autoDarkMode();
        const bool customGlass = m_appearance.customGlass();
        m_customGlass->setChecked(customGlass);
        m_auto->setChecked(!customGlass && automatic);
        m_glassControls->slider()->setSliderEnabled(customGlass);
        m_glassControls->setExpanded(customGlass);
        for (TextField* field : m_overrideFields) field->setEnabled(customGlass);
        m_livePreview->refresh();
        m_wallpaperMode->setCurrentIndex(m_appearance.backgroundType() == 1 ? 1 : 0);
        const bool solidWallpaper = m_appearance.backgroundType() == 1;
        m_wallpaperColor->setVisible(solidWallpaper);
        m_wallpaperSwatch->setVisible(solidWallpaper);
        m_chooseWallpaper->setVisible(!solidWallpaper);
        if (m_wallpaperColor->text() != m_appearance.backgroundColor())
            m_wallpaperColor->setText(m_appearance.backgroundColor());
        m_wallpaperSwatch->setColor(parseColor(m_appearance.backgroundColor(), themeFallback()));
        Color previewBackground = theme.darkMode ? Color::rgb(0x28282B) : Color::rgb(0xF4F4F6);
        if (customGlass && theme.popoverBgOverride) previewBackground = *theme.popoverBgOverride;
        const Color previewText = theme.darkMode ? Color::rgb(0xF0F0F0) : Color::rgb(0x1A1A1A);
        m_contrastWarning->setVisible(textContrast(previewText, previewBackground) < 4.5);
        m_light->setChecked(!customGlass && !automatic && !theme.darkMode);
        m_dark->setChecked(!customGlass && !automatic && theme.darkMode);
        for (size_t i = 0; i < m_swatches.size(); ++i)
            m_swatches[i]->setChecked(theme.highlight == kAccentColors[i]);
    }

    Appearance m_appearance;
    DockSettings m_dockSettings;
    bayu::base::Subscription m_subscription;
    ImageSelectionItem* m_light;
    ImageSelectionItem* m_dark;
    ImageSelectionItem* m_auto;
    ImageSelectionItem* m_customGlass;
    GlassControls* m_glassControls = nullptr;
    SurfaceLivePreview* m_livePreview = nullptr;
    Label* m_customize = nullptr;
    Label* m_contrastWarning = nullptr;
    std::vector<TextField*> m_overrideFields;
    std::vector<ColorSwatch*> m_overrideSwatches;
    std::vector<std::string> m_overrideKeys;
    std::vector<std::string> m_userPresetNames;
    ComboBox* m_presets = nullptr;
    StandardButton* m_savePreset = nullptr;
    StandardButton* m_loadPreset = nullptr;
    StandardButton* m_renamePreset = nullptr;
    StandardButton* m_deletePreset = nullptr;
    std::unique_ptr<FormDialog> m_presetNameDialog;
    TextField* m_presetNameField = nullptr;
    std::unique_ptr<ConfirmDialog> m_confirmDialog;
    ComboBox* m_wallpaperMode = nullptr;
    TextField* m_wallpaperColor = nullptr;
    ColorSwatch* m_wallpaperSwatch = nullptr;
    IconButton* m_chooseWallpaper = nullptr;
    std::unique_ptr<FileChooser> m_wallpaperChooser;
    std::vector<ImageSelectionItem*> m_layouts;
    std::vector<AccentSwatch*> m_swatches;
    std::unique_ptr<FormDialog> m_colorDialog;
    std::unique_ptr<FormDialog> m_2dColorDialog;
    ColorPicker2D* m_2dPicker = nullptr;
    ColorSwatch* m_2dPreviewSwatch = nullptr;
    std::array<Slider*, 3> m_pickerSliders{};
    TextField* m_pickerHex = nullptr;
    std::string m_pickerKey;
    Color m_pickerColor;
    ColorSwatch* m_pickerSwatch = nullptr;
};

} // namespace

static const PageRegistration registration("appearance", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<AppearancePage>(window);
});

} // namespace settings
