// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

#include "base/i18n.h"
#include "bayu/appearance/appearance.h"
#include "pages/dock/docksettings.h"
#include "ui/icon.h"
#include "ui/animation.h"
#include "ui/layout.h"
#include "ui/cell_layout.h"
#include "ui/segmented_control.h"
#include "ui/painter.h"
#include "ui/segmented_control.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/iconbutton.h"
#include "widgets/imageselectionitem.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/picture.h"
#include "widgets/rowicon.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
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

// The custom-glass controls live in the Themes card and unfold only while
// Custom is selected. Clipping the fixed-height contents makes the card grow
// and shrink with the same short animation.
class GlassControls final : public View
{
public:
    GlassControls()
    {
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
        if (expanded)
            setVisible(true);
        if (!window()) {
            m_reveal = expanded ? 1 : 0;
            setVisible(expanded);
            requestLayout();
            return;
        }
        if (!m_animation) {
            m_animation = std::make_unique<Animation>(window());
            m_animation->setDuration(std::chrono::milliseconds(180));
            m_animation->setEasing(Animation::Easing::OutCubic);
            m_animation->onUpdate = [this](double value) {
                m_reveal = m_revealFrom + ((m_expanded ? 1.0 : 0.0) - m_revealFrom) * value;
                requestLayout();
                if (value >= 1 && !m_expanded)
                    setVisible(false);
            };
        }
        m_revealFrom = m_reveal;
        m_animation->start();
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
    std::unique_ptr<Animation> m_animation;
    double m_reveal = 0;
    double m_revealFrom = 0;
    bool m_expanded = false;
};

class AppearancePage : public Page
{
public:
    explicit AppearancePage(SettingsWindow& window)
        : Page(window, tr("Appearance"))
    {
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

    void update()
    {
        const Theme& theme = Theme::current();
        const bool automatic = autoDarkMode();
        const bool customGlass = m_appearance.customGlass();
        m_customGlass->setChecked(customGlass);
        m_auto->setChecked(!customGlass && automatic);
        m_glassControls->slider()->setSliderEnabled(customGlass);
        m_glassControls->setExpanded(customGlass);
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
    std::vector<ImageSelectionItem*> m_layouts;
    std::vector<AccentSwatch*> m_swatches;
};

} // namespace

static const PageRegistration registration("appearance", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<AppearancePage>(window);
});

} // namespace settings
