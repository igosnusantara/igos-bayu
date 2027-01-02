// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/controlcenter/status_panel.h"

#include <cstdlib>
#include <array>
#include <cctype>
#include <fstream>
#include <utility>

#include <algorithm>
#include <cmath>

#include "base/i18n.h"
#include "shell/controlcenter/level_slider.h"
#include "shell/controlcenter/panel_style.h"
#include "shell/controlcenter/tiles.h"
#include "shell/notification/weather_widget.h"
#include "toolkit/compositor_colors.h"
#include "ui/animation.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/progress_bar.h"
#include "ui/scroll_view.h"
#include "ui/switch.h"
#include "ui/theme.h"
#include "ui/window.h"

using bayu::i18n::tr;
using bayu::i18n::trNoop;

namespace bayu::shell {

using namespace status_panel;

// The panels' titles: 13 pt.
static constexpr double kTitleFontSize = 13.0 * 4 / 3;
static constexpr double kBadgeSize = 28;
static constexpr double kGlyphSize = 16;
static constexpr double kRowSpacing = 12;
static constexpr double kListSpacing = 2;
static constexpr double kMinimumRowHeight = 36;
// FishUI's Font.DemiBold.
static constexpr int kDemiBold = 600;
static constexpr ui::Color kLightArtwork = ui::Color::rgb(0x383838);
static constexpr ui::Color kWhite = ui::Color::rgb(0xFFFFFF);
// NetworkManager scans only now and then while connected; an open list asks
// for more.
static constexpr std::chrono::milliseconds kScanInterval {15000};

static double windowScale(const ui::View *view)
{
    const ui::Window *window = view->window();
    return window && window->scale() > 0 ? window->scale() : 1;
}

static bool insideRect(const ui::RectF &rect, const ui::PointF &point)
{
    return point.x >= 0 && point.y >= 0 && point.x < rect.width && point.y < rect.height;
}

// CSS's cubic-bezier(x1, y1, x2, y2) at time t, FrameTween's easing.
static double cubicBezier(double x1, double y1, double x2, double y2, double t)
{
    const auto sample = [](double a, double b, double s) {
        return 3 * a * s * (1 - s) * (1 - s) + 3 * b * s * s * (1 - s) + s * s * s;
    };
    double low = 0;
    double high = 1;
    double s = t;
    for (int i = 0; i < 40; ++i) {
        const double x = sample(x1, x2, s);
        if (std::abs(x - t) < 1e-7)
            break;
        if (x < t)
            low = s;
        else
            high = s;
        s = (low + high) / 2;
    }
    return sample(y1, y2, s);
}

// A row's background ink over the panel's surface.
static ui::Color rowColor(bool pressed, bool hovered)
{
    const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
    if (pressed)
        return tokens.activeBg;
    return hovered ? tokens.hoverBg : ui::Color {0, 0, 0, 0};
}

PanelRow::PanelRow()
{
    m_glyph = addChild<ui::Icon>(std::string(), kGlyphSize);
    m_artwork = addChild<SvgIcon>();
    m_artwork->setVisible(false);
    m_label = addChild<ui::Label>();
    m_label->setElide(ui::Label::Elide::Right);
    m_detail = addChild<ui::Label>();
    m_detail->setVisible(false);
    m_trailing = addChild<ui::Label>();
    m_trailing->setVisible(false);
    m_trailing->setElide(ui::Label::Elide::Right);
    m_detail2 = addChild<ui::Label>();
    m_detail2->setVisible(false);
    m_trailing2 = addChild<ui::Label>();
    m_trailing2->setVisible(false);
    m_trailing2->setElide(ui::Label::Elide::Right);
    m_busy = addChild<ui::BusyIndicator>();
    m_busy->setRunning(false);
    m_busy->setVisible(false);
    m_lock = addChild<ui::Icon>("lock", kGlyphSize);
    m_lock->setVisible(false);
    setTracksHover(true);
}

PanelRow::~PanelRow() = default;

void PanelRow::setGlyph(std::string name)
{
    m_glyph->setIconName(std::move(name));
    m_glyph->setVisible(true);
    m_artwork->setVisible(false);
}

void PanelRow::setArtwork(std::string file)
{
    m_artwork->setFile(std::move(file));
    m_artwork->setVisible(true);
    m_glyph->setVisible(false);
}

void PanelRow::setText(std::string text)
{
    if (text != m_label->text()) {
        m_label->setText(std::move(text));
        requestLayout();
    }
}

void PanelRow::setDetail(std::string detail)
{
    m_detail->setVisible(!detail.empty());
    m_detail->setText(std::move(detail));
    requestLayout();
}

std::string PanelRow::detailText() const
{
    return m_detail->text();
}

void PanelRow::setTrailing(std::string text)
{
    m_trailing->setVisible(!text.empty());
    m_trailing->setText(std::move(text));
    requestLayout();
}

std::string PanelRow::trailingText() const
{
    return m_trailing->text();
}

void PanelRow::setDetail2(std::string label, std::string value)
{
    m_detail2->setText(std::move(label));
    m_trailing2->setText(std::move(value));
    const bool visible = !m_detail2->text().empty() || !m_trailing2->text().empty();
    m_detail2->setVisible(visible);
    m_trailing2->setVisible(!m_trailing2->text().empty());
    requestLayout();
}

std::string PanelRow::detail2Label() const
{
    return m_detail2->text();
}

std::string PanelRow::detail2Value() const
{
    return m_trailing2->text();
}

void PanelRow::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    requestLayout();
    requestPaint();
}

void PanelRow::setBold(bool bold)
{
    m_label->setWeight(bold ? kDemiBold : 400);
}

void PanelRow::setBusy(bool busy)
{
    if (busy == m_busy->isVisible())
        return;
    m_busy->setVisible(busy);
    m_busy->setRunning(busy);
    requestLayout();
}

void PanelRow::setLocked(bool locked)
{
    if (locked == m_lock->isVisible())
        return;
    m_lock->setVisible(locked);
    requestLayout();
}

void PanelRow::setRowEnabled(bool enabled)
{
    if (enabled == m_rowEnabled)
        return;
    m_rowEnabled = enabled;
    if (!enabled)
        m_pressed = false;
    m_label->setOpacity(enabled ? 1 : 0.6);
    m_trailing->setOpacity(enabled ? 1 : 0.6);
    m_trailing2->setOpacity(enabled ? 1 : 0.6);
    requestPaint();
}

double PanelRow::contentHeight() const
{
    double text = m_label->sizeHint().height;
    if (m_detail->isVisible())
        text += 3 + m_detail->sizeHint().height;
    if (m_detail2->isVisible())
        text += 3 + m_detail2->sizeHint().height;
    return std::max(kBadgeSize, text);
}

double PanelRow::heightForWidth(double) const
{
    return std::max(kMinimumRowHeight, contentHeight() + 8);
}

void PanelRow::layout()
{
    const ui::Theme &theme = ui::Theme::current();
    const bool white = theme.darkMode || m_active;
    m_glyph->setColor(white ? kWhite : kLightArtwork);
    m_artwork->setTint(white ? kWhite : kLightArtwork);
    m_lock->setColor(panel::secondaryTextColor());
    m_detail->setColor(panel::secondaryTextColor());
    m_trailing->setColor(panel::secondaryTextColor());
    m_detail2->setColor(panel::secondaryTextColor());
    m_trailing2->setColor(panel::secondaryTextColor());

    // The background reaches past the row's padding to kBackgroundMargin.
    const double inset = kRowMargin - kBackgroundMargin + kRowInset;
    const double height = geometry().height;
    const ui::RectF badge {inset, (height - kBadgeSize) / 2, kBadgeSize, kBadgeSize};
    const ui::RectF glyph {badge.x + (kBadgeSize - kGlyphSize) / 2, badge.y + (kBadgeSize - kGlyphSize) / 2,
                           kGlyphSize, kGlyphSize};
    m_glyph->setGeometry(glyph);
    m_artwork->setGeometry(glyph);

    double right = geometry().width - inset;
    if (m_lock->isVisible()) {
        m_lock->setGeometry({right - kGlyphSize, (height - kGlyphSize) / 2, kGlyphSize, kGlyphSize});
        right -= kGlyphSize + kRowSpacing;
    }
    if (m_busy->isVisible()) {
        m_busy->setGeometry({right - 18, (height - 18) / 2, 18, 18});
        right -= 18 + kRowSpacing;
    }
    const double x = badge.x + kBadgeSize + kRowSpacing;
    const double labelHeight = m_label->sizeHint().height;
    const double detailHeight = m_detail->isVisible() ? m_detail->sizeHint().height : 0;
    const double detail2Height = m_detail2->isVisible() ? m_detail2->sizeHint().height : 0;
    const double textHeight = labelHeight + (m_detail->isVisible() ? 3 + detailHeight : 0)
            + (m_detail2->isVisible() ? 3 + detail2Height : 0);
    const double top = (height - textHeight) / 2;
    double y = top;

    m_label->setGeometry({x, y, std::max(0.0, right - x), labelHeight});
    y += labelHeight;

    const auto line = [&](ui::Label *label, ui::Label *value, double lineHeight) {
        y += 3;
        double lineRight = right;
        if (value->isVisible()) {
            const double width = std::min(value->sizeHint().width, std::max(0.0, right - x - kRowSpacing));
            value->setGeometry({right - width, y, width, value->sizeHint().height});
            lineRight -= width + kRowSpacing;
        }
        label->setGeometry({x, y, std::max(0.0, lineRight - x), lineHeight});
        y += lineHeight;
    };

    if (m_detail->isVisible())
        line(m_detail, m_trailing, detailHeight);
    if (m_detail2->isVisible())
        line(m_detail2, m_trailing2, detail2Height);
}

void PanelRow::paint(ui::Painter &painter)
{
    const bool enabled = m_rowEnabled && isEnabled();
    const ui::Color background = rowColor(enabled && m_pressed, enabled && isHovered());
    if (background.a > 0)
        painter.fillRoundedRect(localRect(), kBackgroundRadius, background);
    const ui::Color surface = panel::statusSurfaceColor();
    // A step past the row's hover ink, so the badge still shows on a hovered row.
    const ui::Color badge = m_active ? toolkit::BayuSurfaceTokens::current().accent
                                     : panel::on(surface, panel::isDark(surface) ? 0.16 : 0.12);
    const double inset = kRowMargin - kBackgroundMargin + kRowInset;
    const ui::RectF slot {inset, (geometry().height - kBadgeSize) / 2, kBadgeSize, kBadgeSize};
    const ui::RectF plate = panel::parityPlate(slot, kGlyphSize, painter.scale());
    painter.fillRoundedRect(plate, plate.width / 2, badge);
}

void PanelRow::hoverChanged()
{
    requestPaint();
}

void PanelRow::pointerPress(const ui::PointerEvent &event)
{
    if (event.button != ui::MouseButton::Left || !m_rowEnabled)
        return;
    m_pressed = true;
    requestPaint();
}

void PanelRow::pointerRelease(const ui::PointerEvent &event)
{
    if (event.button != ui::MouseButton::Left || !m_pressed)
        return;
    m_pressed = false;
    requestPaint();
    if (insideRect(localRect(), event.position) && m_rowEnabled && onClicked)
        onClicked();
}

// The settings link: its text where the rows' text is, its background 6
// above and below the text and out to kBackgroundMargin from the sides.
class StatusPanelView::SettingsLink final : public ui::View
{
public:
    explicit SettingsLink(std::string text)
    {
        m_label = addChild<ui::Label>(std::move(text));
        m_label->setVerticallyCentered(true);
        setTracksHover(true);
    }

    void setText(std::string text)
    {
        m_label->setText(std::move(text));
        requestLayout();
    }

    // The text's own height, at least 20.
    double textHeight() const { return std::max(20.0, m_label->sizeHint().height); }

    std::function<void()> onClicked;

    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double inset = kHorizontalPadding - kBackgroundMargin;
        m_label->setGeometry({inset, kRowInset, geometry().width - 2 * inset, textHeight()});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::Color background = rowColor(m_pressed, isHovered());
        if (background.a > 0)
            painter.fillRoundedRect(localRect(), kBackgroundRadius, background);
    }

    void hoverChanged() override { requestPaint(); }

    void pointerPress(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        m_pressed = true;
        requestPaint();
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left || !m_pressed)
            return;
        m_pressed = false;
        requestPaint();
        if (insideRect(localRect(), event.position) && onClicked)
            onClicked();
    }

private:
    ui::Label *m_label;
    bool m_pressed = false;
};

StatusPanelView::StatusPanelView(std::string title, std::string settingsText, std::string settingsPage,
                                 ControlCenterServices &services)
    : m_services(services)
    , m_settingsPage(std::move(settingsPage))
{
    m_clip = addChild<ui::View>();
    m_clip->setClipsChildren(true);
    m_body = m_clip->addChild<ui::View>();
    m_title = m_clip->addChild<ui::Label>(std::move(title));
    m_title->setFontSize(kTitleFontSize);
    m_title->setElide(ui::Label::Elide::Right);
    m_detail = m_clip->addChild<ui::Label>();
    m_detail->setVisible(false);
    m_link = addChild<SettingsLink>(std::move(settingsText));
    m_link->onClicked = [this] {
        if (onCloseRequested)
            onCloseRequested();
        m_services.openSettings(m_settingsPage.empty() ? std::vector<std::string>()
                                                       : std::vector<std::string> {"-m", m_settingsPage});
    };
}

StatusPanelView::~StatusPanelView() = default;

ui::View *StatusPanelView::settingsLink() const
{
    return m_link;
}

void StatusPanelView::setTitles(std::string title, std::string settingsText)
{
    m_title->setText(std::move(title));
    m_link->setText(std::move(settingsText));
    requestLayout();
}

void StatusPanelView::setTitleDetail(std::string detail)
{
    m_detail->setVisible(!detail.empty());
    m_detail->setText(std::move(detail));
    requestLayout();
}

void StatusPanelView::setAccessory(ui::View *accessory)
{
    m_accessory = accessory;
    requestLayout();
}

void StatusPanelView::setBodyVisible(bool visible)
{
    if (visible == m_bodyVisible)
        return;
    m_bodyVisible = visible;
    contentChanged();
}

void StatusPanelView::setMaximumHeight(double height)
{
    if (height == m_maximumHeight)
        return;
    m_maximumHeight = height;
    contentChanged();
}

double StatusPanelView::headerHeight() const
{
    // The capitals' top is as far from the edge as the text is from the side,
    // and the body as far below the baseline.
    const double textBaseline = kHorizontalPadding - kContentPadding + m_title->capHeight();
    return textBaseline + kHorizontalPadding - kSectionSpacing;
}

double StatusPanelView::footerHeight() const
{
    // The separator 12 below the body and 12 above the link; the link
    // kRowInset clear of the bottom for its background.
    const double separator = kSectionSpacing + std::max(0.0, kSeparatorSpacing - kSectionSpacing) + 1
            + std::max(0.0, kSeparatorSpacing - kSectionSpacing);
    return separator + kSectionSpacing + m_link->textHeight() + kRowInset;
}

double StatusPanelView::layoutHeight() const
{
    return m_bodyVisible ? headerHeight() + kSectionSpacing + bodyHeight() : headerHeight();
}

double StatusPanelView::contentHeight() const
{
    const double height = std::ceil(kContentPadding + layoutHeight() + footerHeight() + kBottomPadding);
    return m_maximumHeight > 0 ? std::min(height, m_maximumHeight) : height;
}

double StatusPanelView::bodyMaximumHeight() const
{
    return std::floor(m_maximumHeight - kContentPadding - kBottomPadding - headerHeight() - footerHeight()
                      - kSectionSpacing);
}

double StatusPanelView::footerTop() const
{
    // Where the content ends, so a fraction left over by the whole-pixel
    // height goes below the footer, not above it.
    const double rest = std::min(kContentPadding + layoutHeight(),
                                 contentHeight() - kBottomPadding - footerHeight());
    return rest + m_shownBottom - contentHeight();
}

void StatusPanelView::setShown(bool shown)
{
    m_shown = shown;
    if (!shown) {
        if (m_tween)
            m_tween->stop();
        setShownBottom(contentHeight());
        m_reach = m_shownBottom;
    }
}

void StatusPanelView::contentChanged()
{
    animateTo(contentHeight());
    requestLayout();
}

void StatusPanelView::animateTo(double target)
{
    if (target == m_tweenTarget && (m_tween && m_tween->isRunning()))
        return;
    // A hidden window jumps to its height.
    if (!m_shown || !window()) {
        if (m_tween)
            m_tween->stop();
        m_tweenTarget = target;
        m_reach = target;
        setShownBottom(target);
        return;
    }
    if (target == m_shownBottom) {
        m_tweenTarget = target;
        return;
    }
    if (!m_tween) {
        m_tween = std::make_unique<ui::Animation>(window());
        m_tween->setDuration(kHeightDuration);
        m_tween->setEasing(ui::Animation::Easing::Linear);
        m_tween->onUpdate = [this](double t) {
            const double eased = cubicBezier(0.25, 1, 0.5, 1, t);
            setShownBottom(m_tweenFrom + (m_tweenTarget - m_tweenFrom) * eased);
        };
        m_tween->onFinished = [this] {
            m_reach = m_tweenTarget;
            requestLayout();
        };
    }
    m_tween->stop();
    m_tweenFrom = m_shownBottom;
    m_tweenTarget = target;
    m_reach = std::max(m_tweenFrom, target);
    m_tween->start();
}

void StatusPanelView::setShownBottom(double bottom)
{
    if (bottom == m_shownBottom)
        return;
    m_shownBottom = bottom;
    requestLayout();
    requestPaint();
    if (onShownBottomChanged)
        onShownBottomChanged();
}

void StatusPanelView::layout()
{
    const double scale = windowScale(this);
    const double textBaseline = kHorizontalPadding - kContentPadding + m_title->capHeight();
    const double footer = footerTop();
    // Reveals and hides the body while the height animates.
    m_clip->setGeometry({0, kContentPadding, kWidth, std::max(0.0, footer - kContentPadding)});

    const double headerX = kHorizontalPadding;
    double headerRight = kWidth - kHorizontalPadding;
    if (m_accessory) {
        const ui::SizeF size = m_accessory->sizeHint();
        // Centred on the capitals.
        const double capCenter = snapToDevice(snapToDevice(textBaseline, scale) - m_title->capHeight() / 2, scale);
        m_accessory->setGeometry({headerRight - size.width, capCenter - size.height / 2, size.width, size.height});
        headerRight -= size.width + kSectionSpacing;
    }
    if (m_detail->isVisible()) {
        m_detail->setColor(panel::secondaryTextColor());
        const double width = m_detail->sizeHint().width;
        m_detail->setGeometry({headerRight - width, alignedLabelTop(m_detail, textBaseline, scale), width,
                               m_detail->sizeHint().height});
        headerRight -= width + kSectionSpacing;
    }
    m_title->setGeometry({headerX, alignedLabelTop(m_title, textBaseline, scale),
                          std::max(0.0, headerRight - headerX), m_title->sizeHint().height});

    // The body stays drawn while the panel closes over it.
    m_body->setVisible(m_bodyVisible || m_reach > contentHeight());
    m_body->setGeometry({0, 0, kWidth, std::max(0.0, m_maximumHeight)});
    layoutBody(headerHeight() + kSectionSpacing);

    const double linkTop = footer + kSeparatorSpacing + 1 + std::max(0.0, kSeparatorSpacing - kSectionSpacing)
            + kSectionSpacing;
    m_link->setGeometry({kBackgroundMargin, linkTop - kRowInset, kWidth - 2 * kBackgroundMargin,
                         m_link->textHeight() + 2 * kRowInset});
}

void StatusPanelView::paint(ui::Painter &painter)
{
    // The separator above the settings link.
    const double y = footerTop() + kSeparatorSpacing;
    painter.fillRect({kHorizontalPadding, y, kWidth - 2 * kHorizontalPadding, 1}, panel::textColor(0.08));
}

// A 1 px line of the text colour at 0.08, as the panels' separators.
class Separator final : public ui::View
{
protected:
    void paint(ui::Painter &painter) override { painter.fillRect(localRect(), panel::textColor(0.08)); }
};

// A gap between the network panel's sections.
class SectionSpacer final : public ui::View
{
public:
    explicit SectionSpacer(double height)
        : m_height(height)
    {
    }

    ui::SizeF sizeHint() const override { return {0, m_height}; }

private:
    double m_height;
};

class NetworkToggleRow final : public ui::View
{
public:
    NetworkToggleRow(std::string title, std::string detail)
        : m_title(addChild<ui::Label>(std::move(title)))
        , m_detail(addChild<ui::Label>(std::move(detail)))
        , m_switch(addChild<ui::Switch>())
    {
        m_title->setWeight(kDemiBold);
        m_detail->setColor(panel::secondaryTextColor());
        m_title->setElide(ui::Label::Elide::Right);
        m_detail->setElide(ui::Label::Elide::Right);
        m_switch->setPadding({0, 0, 0, 0});
        m_switch->setLayoutHints({.preferredHeight = kHeaderHeight});
    }

    ui::Switch *switchButton() const { return m_switch; }
    void setDetail(std::string detail) { m_detail->setText(std::move(detail)); }

    double heightForWidth(double) const override { return 64; }

protected:
    void layout() override
    {
        const double inset = 14;
        const double switchWidth = m_switch->sizeHint().width;
        const double titleHeight = m_title->sizeHint().height;
        const double detailHeight = m_detail->sizeHint().height;
        const double textWidth = std::max(0.0, geometry().width - 2 * inset - switchWidth - 12);
        const double top = (geometry().height - titleHeight - detailHeight - 3) / 2;
        m_title->setGeometry({inset, top, textWidth, titleHeight});
        m_detail->setGeometry({inset, top + titleHeight + 3, textWidth, detailHeight});
        m_switch->setGeometry({geometry().width - inset - switchWidth,
                               (geometry().height - m_switch->sizeHint().height) / 2,
                               switchWidth, m_switch->sizeHint().height});
    }

    void paint(ui::Painter &painter) override
    {
        painter.fillRoundedRect(localRect(), 9, panel::statusSurfaceColor());
    }

private:
    ui::Label *m_title;
    ui::Label *m_detail;
    ui::Switch *m_switch;
};

class NetworkDisclosure final : public ui::View
{
public:
    explicit NetworkDisclosure(std::string text)
        : m_label(addChild<ui::Label>(std::move(text)))
        , m_icon(addChild<ui::Icon>("chevron-down", kGlyphSize))
    {
        m_label->setWeight(kDemiBold);
        m_icon->setColor(panel::secondaryTextColor());
        setTracksHover(true);
    }

    std::function<void()> onClicked;
    void setExpanded(bool expanded)
    {
        m_icon->setIconName(expanded ? "chevron-down" : "chevron-right");
    }
    double heightForWidth(double) const override { return 32; }
    bool acceptsPointer() const override { return true; }

protected:
    void layout() override
    {
        const double height = geometry().height;
        m_icon->setGeometry({geometry().width - kGlyphSize, (height - kGlyphSize) / 2, kGlyphSize, kGlyphSize});
        m_label->setGeometry({0, (height - m_label->sizeHint().height) / 2,
                              std::max(0.0, geometry().width - kGlyphSize - 8), m_label->sizeHint().height});
    }

    void paint(ui::Painter &painter) override
    {
        if (isHovered())
            painter.fillRoundedRect(localRect(), 6, toolkit::BayuSurfaceTokens::current().hoverBg);
    }

    void pointerPress(const ui::PointerEvent &event) override
    {
        m_pressed = event.button == ui::MouseButton::Left;
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        const bool clicked = m_pressed && event.button == ui::MouseButton::Left
                && localRect().contains(event.position);
        m_pressed = false;
        if (clicked && onClicked)
            onClicked();
    }

private:
    ui::Label *m_label;
    ui::Icon *m_icon;
    bool m_pressed = false;
};

// Connection information uses two compact columns so the active connection
// remains readable without pushing the network list below the fold.
class NetworkDetailsGrid final : public ui::View
{
public:
    explicit NetworkDetailsGrid(const WirelessLinkDetails &link)
    {
        const std::array<std::pair<std::string, std::string>, 12> details {{
                {tr("IP Address"), link.ipAddress}, {tr("Tx Rate"), link.txRate},
                {tr("Router"), link.gateway}, {tr("RSSI"), link.signal},
                {tr("Security"), link.security}, {tr("Channel"), link.channel},
                {tr("BSSID"), link.bssid}, {tr("City"), WeatherWidget::configuredCity()},
                {tr("MAC"), link.macAddress}, {tr("Device"), link.interfaceName},
                {tr("Generation"), link.phyMode}, {tr("DNS"), link.dns},
        }};
        for (size_t i = 0; i < details.size(); ++i) {
            const auto &[name, value] = details[i];
            ui::Label *label = addChild<ui::Label>(name);
            std::string displayValue = value;
            if (i == details.size() - 1) {
                const size_t first = displayValue.find(',');
                if (first != std::string::npos)
                    displayValue.erase(first);
            }
            ui::Label *val = addChild<ui::Label>(displayValue.empty() ? tr("N/A") : displayValue);
            val->setColor(panel::secondaryTextColor());
            label->setElide(ui::Label::Elide::Right);
            val->setElide(ui::Label::Elide::Right);
            m_labels.push_back(label);
            m_values.push_back(val);
            if (i == details.size() - 1) {
                m_dnsSecond = addChild<ui::Label>();
                m_dnsSecond->setColor(panel::secondaryTextColor());
                m_dnsSecond->setElide(ui::Label::Elide::Right);
                std::string remaining = value;
                const size_t first = remaining.find(',');
                if (first != std::string::npos) {
                    remaining.erase(0, first + 1);
                    const size_t start = remaining.find_first_not_of(" \t");
                    if (start != std::string::npos) {
                        remaining.erase(0, start);
                        const size_t next = remaining.find(',');
                        if (next != std::string::npos)
                            remaining.erase(next);
                        m_dnsSecond->setText(remaining);
                    }
                }
            }
        }
    }

    double heightForWidth(double) const override
    {
        return 6 * kCellHeight;
    }

protected:
    void layout() override
    {
        const double gap = 12;
        const double columnWidth = (geometry().width - gap) / 2;
        for (size_t i = 0; i < m_labels.size(); ++i) {
            const size_t column = i % 2;
            const size_t row = i / 2;
            const double x = column * (columnWidth + gap);
            const double y = row * kCellHeight;
            m_labels[i]->setGeometry({x, y, columnWidth, m_labels[i]->sizeHint().height});
            m_values[i]->setGeometry({x, y + 20, columnWidth, m_values[i]->sizeHint().height});
        }
        if (m_dnsSecond && !m_dnsSecond->text().empty()) {
            const double x = columnWidth + gap;
            const double y = 5 * kCellHeight;
            m_dnsSecond->setGeometry({x, y + 38, columnWidth, m_dnsSecond->sizeHint().height});
        }
    }

private:
    static constexpr double kCellHeight = 56;
    std::vector<ui::Label *> m_labels;
    std::vector<ui::Label *> m_values;
    ui::Label *m_dnsSecond = nullptr;
};

// The networks, laid out in the scroll view edge to edge so its bar sits on
// the panel's edge. Headings take the panel's text inset; rows reach the
// background margin.
class NetworkPanel::List final : public ui::View
{
public:
    double heightForWidth(double) const override
    {
        double height = 0;
        int count = 0;
        const auto add = [&height, &count](double itemHeight) {
            if (count > 0)
                height += kListSpacing;
            height += itemHeight;
            ++count;
        };
        for (const auto &child : children()) {
            if (!child->isVisible())
                continue;
            add(child->heightForWidth(kWidth));
        }
        return height;
    }

protected:
    void layout() override
    {
        double y = 0;
        for (const auto &child : children()) {
            if (!child->isVisible())
                continue;
            place(child.get(), y);
        }
    }

private:
    void place(ui::View *child, double &y)
    {
        const double height = child->heightForWidth(kWidth);
        const bool heading = child->name() == "heading";
        const bool spacer = child->name() == "spacer";
        const bool detail = child->name() == "disclosure" || child->name() == "details-grid";
        const bool networkHeading = child->name() == "other-heading";
        const double x = heading ? kHorizontalPadding
                : networkHeading ? kBackgroundMargin + 14
                : detail ? kBackgroundMargin + 14
                         : spacer ? 0 : kBackgroundMargin;
        const double width = heading ? kWidth - 2 * kHorizontalPadding
                : networkHeading ? geometry().width - 2 * kBackgroundMargin - 14
                : detail ? geometry().width - 2 * kBackgroundMargin - 14
                         : spacer ? kWidth : geometry().width - 2 * kBackgroundMargin;
        child->setGeometry({x, y, width, height});
        y += height + kListSpacing;
    }

};

NetworkPanel::NetworkPanel(ControlCenterServices &services)
    : StatusPanelView(tr("Network Connections"), tr("Network Settings"), "network", services)
{
    m_scroll = body()->addChild<ui::ScrollView>();
    m_scroll->setScrollDirections(false, true);
    m_list = m_scroll->setContent<List>();
    m_scanTimer.setInterval(kScanInterval);
    m_scanTimer.onTimeout = [this] { this->services().requestScan(); };
    rebuild();
    refresh();
}

NetworkPanel::~NetworkPanel() = default;

void NetworkPanel::opened()
{
    setShownForScans(true);
    if (services().wirelessEnabled())
        services().requestScan();
}

void NetworkPanel::retranslate()
{
    setTitles(tr("Network Connections"), tr("Network Settings"));
    rebuild();
    contentChanged();
}

void NetworkPanel::setShownForScans(bool shown)
{
    if (shown && services().wirelessEnabled())
        m_scanTimer.start();
    else
        m_scanTimer.stop();
}

void NetworkPanel::rebuild()
{
    while (!m_list->children().empty())
        m_list->takeChild(m_list->children().front().get());
    m_vpnHeading = nullptr;
    m_hotspot = nullptr;
    m_detailsToggle = nullptr;
    m_detailsGrid = nullptr;
    m_switch = nullptr;
    m_wiredSwitch = nullptr;
    m_connectedRows.clear();
    m_vpnRows.clear();
    m_rows.clear();

    const auto addHeading = [this](std::string text, const char *name = "heading") {
        ui::Label *heading = m_list->addChild<ui::Label>(std::move(text));
        heading->setName(name);
        heading->setWeight(kDemiBold);
        heading->setColor(panel::secondaryTextColor());
        return heading;
    };
    const auto addSpacer = [this] {
        SectionSpacer *spacer = m_list->addChild<SectionSpacer>(kSectionSpacing);
        spacer->setName("spacer");
        return spacer;
    };

    const bool wiredAvailable = services().wiredHardwareEnabled() || services().wiredConnected();
    if (wiredAvailable) {
        std::string wiredDetail = services().wiredConnected() ? tr("Connected") : tr("Disconnected");
        if (!services().wiredName().empty())
            wiredDetail += " · " + services().wiredName();
        NetworkToggleRow *ethernet = m_list->addChild<NetworkToggleRow>(tr("Ethernet"), wiredDetail);
        ethernet->setName("toggle");
        m_wiredSwitch = ethernet->switchButton();
        m_wiredSwitch->setEnabled(services().wiredHardwareEnabled());
        m_wiredSwitch->setChecked(services().wiredEnabled());
        m_wiredSwitch->onToggled = [this](bool enabled) { this->services().enableWired(enabled); };
    }

    for (const NetworkConnection &connection : m_connected) {
        PanelRow *row = m_list->addChild<PanelRow>();
        row->setGlyph("network-wired");
        row->setText(connection.name);
        std::string info = connection.detail;
        if (!connection.detail.empty()) {
            std::ifstream sf("/sys/class/net/" + connection.detail + "/speed");
            int speedMbps = 0;
            if (sf >> speedMbps && speedMbps > 0)
                info += " · " + std::to_string(speedMbps) + " Mbps";
        }
        if (!info.empty()) {
            row->setDetail(connection.primary ? tr("Primary") : tr("Connected"));
            row->setTrailing(info);
        }
        if (!connection.address.empty())
            row->setDetail2(tr("IP address"), connection.address);
        row->setActive(connection.primary);
        row->setBold(connection.state == NetworkConnection::State::Activated);
        row->setBusy(connection.state == NetworkConnection::State::Activating);
        row->onClicked = [this, addr = connection.address] {
            if (!addr.empty()) {
                const std::string cmd = "printf '%s' '" + addr + "' | wl-copy 2>/dev/null &";
                [[maybe_unused]] const int rc = std::system(cmd.c_str());
            }
            this->services().openSettings({"-m", "ethernet"});
            if (onCloseRequested)
                onCloseRequested();
        };
        m_connectedRows.push_back(row);
    }
    const bool connected = !m_connected.empty();

    const WirelessLinkDetails link = services().wirelessLinkDetails();
    const bool wifiConnected = m_wirelessEnabled && !services().wirelessName().empty();
    if (services().wirelessHardwareEnabled() || m_wirelessEnabled) {
        std::string wifiDetail = m_wirelessEnabled ? tr("Enabled") : tr("Off");
        if (wifiConnected) {
            wifiDetail = tr("Connected") + std::string(" · ") + services().wirelessName();
        }
        NetworkToggleRow *wifiToggle = m_list->addChild<NetworkToggleRow>(tr("Wi-Fi"), wifiDetail);
        wifiToggle->setName("toggle");
        m_switch = wifiToggle->switchButton();
        m_switch->setEnabled(services().wirelessHardwareEnabled());
        m_switch->setChecked(m_wirelessEnabled);
        m_switch->onToggled = [this](bool enabled) {
            this->services().enableWireless(enabled);
            if (enabled)
                this->services().requestScan();
        };
    }

    if (m_wirelessEnabled && !services().wirelessName().empty()) {
        NetworkDisclosure *details = m_list->addChild<NetworkDisclosure>(
                std::string(tr("Details")) + " · " + services().wirelessName());
        details->setName("disclosure");
        details->setExpanded(true);
        m_detailsToggle = details;
        NetworkDetailsGrid *grid = m_list->addChild<NetworkDetailsGrid>(link);
        grid->setName("details-grid");
        m_detailsGrid = grid;
        details->onClicked = [this, details, grid] {
            const bool expanded = !grid->isVisible();
            grid->setVisible(expanded);
            details->setExpanded(expanded);
            m_list->requestLayout();
            contentChanged();
        };
    }

    m_hotspot = m_list->addChild<PanelRow>();
    m_hotspot->setGlyph("network-wireless-hotspot");
    m_hotspot->setActive(true);
    m_hotspot->setBold(true);
    m_hotspot->setDetail(tr("Hotspot"));
    m_hotspot->setText(services().hotspotName());
    m_hotspot->onClicked = [this] { this->services().stopHotspot(); };

    m_networkHeading = addHeading(tr("SSID"), "other-heading");
    m_networkHeading->setColor(panel::textColor());

    for (size_t i = 0; i < m_networks.size(); ++i) {
        const WirelessNetwork &network = m_networks[i];
        PanelRow *row = m_list->addChild<PanelRow>();
        const bool active = network.state == WirelessNetwork::State::Activated;
        row->setGlyph(network.icon);
        row->setText(network.name);
        // The connected network is marked by its accent badge alone.
        row->setActive(active);
        row->setBold(active);
        row->setBusy(network.state == WirelessNetwork::State::Activating);
        row->setLocked(network.security != WirelessNetwork::Security::None
                       && network.security != WirelessNetwork::Security::Unknown);
        row->setRowEnabled(active || network.state == WirelessNetwork::State::Deactivated);
        row->onClicked = [this, i] {
            if (i >= m_networks.size())
                return;
            if (this->services().activateNetwork(m_networks[i]) && onCloseRequested)
                onCloseRequested();
        };
        m_rows.push_back(row);
    }

    SectionSpacer *vpnSpacer = addSpacer();
    m_vpnHeading = addHeading(tr("VPN"));
    for (size_t i = 0; i < m_vpns.size(); ++i) {
        const NetworkConnection &vpn = m_vpns[i];
        PanelRow *row = m_list->addChild<PanelRow>();
        const bool active = vpn.state == NetworkConnection::State::Activated;
        row->setGlyph(vpn.icon.empty() ? "network-vpn" : vpn.icon);
        row->setText(vpn.name);
        if (!vpn.statusMessage.empty()) {
            row->setDetail(vpn.statusMessage);
        } else if (!vpn.detail.empty()) {
            row->setDetail(tr("Type"));
            row->setTrailing(vpn.detail);
        }
        if (!vpn.address.empty())
            row->setDetail2(tr("Address"), vpn.address);
        row->setActive(active);
        row->setBold(active);
        row->setBusy(vpn.state == NetworkConnection::State::Activating);
        row->setRowEnabled(vpn.canActivate || active);
        row->onClicked = [this, i] {
            if (i < m_vpns.size())
                this->services().toggleConnection(m_vpns[i]);
        };
        m_vpnRows.push_back(row);
    }

    const bool wifi = m_wirelessHardwareEnabled || m_wirelessEnabled;
    const bool vpns = !m_vpns.empty();
    m_hotspot->setVisible(m_hotspotActive);
    if (m_detailsToggle)
        m_detailsToggle->setVisible(wifiConnected);
    if (m_detailsGrid)
        m_detailsGrid->setVisible(wifiConnected);
    m_networkHeading->setVisible(wifi && m_wirelessEnabled);
    for (PanelRow *row : m_rows)
        row->setVisible(wifi && m_wirelessEnabled);
    m_vpnHeading->setVisible(vpns);
    vpnSpacer->setVisible(vpns && (connected || wifi || wiredAvailable));

    setBodyVisible(wiredAvailable || connected || wifi || vpns);
    m_list->requestLayout();
}

void NetworkPanel::refresh()
{
    ControlCenterServices &services = this->services();
    if (m_switch) {
        m_switch->setEnabled(services.wirelessHardwareEnabled());
        m_switch->setChecked(services.wirelessEnabled());
    }
    setShownForScans(isShown());

    std::vector<NetworkConnection> connections = services.networkConnections();
    std::vector<NetworkConnection> connected;
    std::vector<NetworkConnection> vpns;
    for (NetworkConnection &connection : connections) {
        if (connection.type == NetworkConnection::Type::Vpn)
            vpns.push_back(std::move(connection));
        else if (connection.type == NetworkConnection::Type::Wired
                 && connection.state == NetworkConnection::State::Activated)
            connected.push_back(std::move(connection));
    }

    const std::vector<WirelessNetwork> networks = services.wirelessNetworks();
    const WirelessLinkDetails link = services.wirelessLinkDetails();
    setTitleDetail(services.wirelessName().empty() && !services.wiredConnected() ? tr("Disconnected") : "");
    const bool hotspot = services.hotspotActive();
    const bool wireless = services.wirelessEnabled();
    const bool wirelessHardware = services.wirelessHardwareEnabled();
    const bool wiredEnabled = services.wiredEnabled();
    const bool wiredHardware = services.wiredHardwareEnabled();
    const bool changed = networks != m_networks || connected != m_connected || vpns != m_vpns
            || hotspot != m_hotspotActive || wireless != m_wirelessEnabled
            || wirelessHardware != m_wirelessHardwareEnabled || wiredEnabled != m_wiredEnabled
            || wiredHardware != m_wiredHardwareEnabled || link != m_linkDetails;
    m_networks = networks;
    m_connected = std::move(connected);
    m_vpns = std::move(vpns);
    m_hotspotActive = hotspot;
    m_wirelessEnabled = wireless;
    m_wirelessHardwareEnabled = wirelessHardware;
    m_wiredEnabled = wiredEnabled;
    m_wiredHardwareEnabled = wiredHardware;
    m_linkDetails = link;
    if (changed)
        rebuild();
    contentChanged();
}

double NetworkPanel::listHeight() const
{
    return m_list->heightForWidth(kWidth);
}

double NetworkPanel::bodyHeight() const
{
    const bool listed = !m_connected.empty() || !m_vpns.empty()
            || m_wiredHardwareEnabled || m_wirelessHardwareEnabled
            || (m_wirelessEnabled && (!m_networks.empty() || m_hotspotActive));
    return listed ? std::min(listHeight(), std::max(0.0, bodyMaximumHeight())) : 0;
}

void NetworkPanel::layoutBody(double top)
{
    const bool listed = !m_connected.empty() || !m_vpns.empty()
            || m_wiredHardwareEnabled || m_wirelessHardwareEnabled
            || (m_wirelessEnabled && (!m_networks.empty() || m_hotspotActive));
    m_scroll->setVisible(listed);
    // The list keeps its final height while the panel moves, so no scroll bar
    // shows on the way.
    const double height = std::min(listHeight(), std::max(0.0, bodyMaximumHeight()));
    m_scroll->setGeometry({0, top, kWidth, height});
}

VolumePanel::VolumePanel(ControlCenterServices &services)
    : StatusPanelView(tr("Sound"), tr("Sound Settings"), "sound", services)
{
    m_noOutput = body()->addChild<ui::Label>(tr("No output device"));
    m_slider = body()->addChild<LevelSlider>();
    m_slider->setRange(0, 1, 0.01);
    m_slider->onMoved = [this](double value) {
        if (!this->services().hasSink())
            return;
        this->services().setVolume(value);
        this->services().setMuted(value == 0);
    };
    // TRANSLATORS: the heading above the list of sound output devices.
    m_heading = body()->addChild<ui::Label>(tr("Output"));
    m_heading->setWeight(kDemiBold);
    refresh();
}

VolumePanel::~VolumePanel() = default;

void VolumePanel::retranslate()
{
    setTitles(tr("Sound"), tr("Sound Settings"));
    m_noOutput->setText(tr("No output device"));
    // TRANSLATORS: the heading above the list of sound output devices.
    m_heading->setText(tr("Output"));
    refresh();
}

void VolumePanel::refresh()
{
    ControlCenterServices &services = this->services();
    const bool sink = services.hasSink();
    m_noOutput->setVisible(!sink);
    m_slider->setVisible(sink);
    m_slider->setValue(sink ? services.volume() : 0);
    m_slider->setIcon(panel::artwork(volumeIconName(sink, services.volume()), false));

    std::vector<AudioOutput> outputs = services.outputs();
    if (outputs != m_outputs) {
        while (m_rows.size() > outputs.size()) {
            body()->takeChild(m_rows.back());
            m_rows.pop_back();
        }
        while (m_rows.size() < outputs.size()) {
            PanelRow *row = body()->addChild<PanelRow>();
            row->setGlyph("audio-volume-high");
            const size_t index = m_rows.size();
            row->onClicked = [this, index] {
                if (index < m_outputs.size() && !m_outputs[index].isDefault)
                    this->services().setDefaultOutput(m_outputs[index].id);
            };
            m_rows.push_back(row);
        }
        for (size_t i = 0; i < outputs.size(); ++i) {
            m_rows[i]->setText(outputs[i].name);
            // The current output is marked by its accent badge alone.
            m_rows[i]->setActive(outputs[i].isDefault);
        }
        m_outputs = std::move(outputs);
    }
    m_heading->setVisible(!m_outputs.empty());
    contentChanged();
}

double VolumePanel::bodyHeight() const
{
    std::vector<double> heights;
    if (m_noOutput->isVisible())
        heights.push_back(m_noOutput->sizeHint().height);
    if (m_slider->isVisible())
        heights.push_back(LevelSlider::kHeight);
    if (!m_outputs.empty()) {
        heights.push_back(2 + m_heading->sizeHint().height);
        double rows = 0;
        for (const PanelRow *row : m_rows)
            rows += row->heightForWidth(kWidth);
        heights.push_back(rows + (m_rows.size() - 1) * kListSpacing);
    }
    double height = 0;
    for (double value : heights)
        height += value;
    return heights.empty() ? 0 : height + (heights.size() - 1) * kSectionSpacing;
}

void VolumePanel::layoutBody(double top)
{
    const double x = kHorizontalPadding;
    const double width = kWidth - 2 * kHorizontalPadding;
    double y = top;
    m_noOutput->setColor(panel::secondaryTextColor());
    m_heading->setColor(panel::secondaryTextColor());
    if (m_noOutput->isVisible()) {
        m_noOutput->setGeometry({x, y, width, m_noOutput->sizeHint().height});
        y += m_noOutput->sizeHint().height + kSectionSpacing;
    }
    if (m_slider->isVisible()) {
        m_slider->setGeometry({x, y, width, LevelSlider::kHeight});
        y += LevelSlider::kHeight + kSectionSpacing;
    }
    if (m_outputs.empty())
        return;
    y += 2;
    m_heading->setGeometry({x, y, width, m_heading->sizeHint().height});
    y += m_heading->sizeHint().height + kSectionSpacing;
    for (PanelRow *row : m_rows) {
        const double height = row->heightForWidth(kWidth);
        row->setGeometry({kBackgroundMargin, y, kWidth - 2 * kBackgroundMargin, height});
        y += height + kListSpacing;
    }
}

static const char *const kProfiles[] = {"power-saver", "balanced", "performance"};
static const char *const kProfileNames[] = {trNoop("Power save"), trNoop("Balanced"), trNoop("Performance")};

BatteryPanel::BatteryPanel(ControlCenterServices &services)
    : StatusPanelView(tr("Battery"), tr("Battery Settings"), "battery", services)
{
    m_source = body()->addChild<ui::Label>();
    m_source->setWrap(true);
    m_state = body()->addChild<ui::Label>();
    m_state->setWrap(true);
    m_separator = body()->addChild<Separator>();
    m_heading = body()->addChild<ui::Label>(tr("Power Mode"));
    m_heading->setWeight(kDemiBold);
    for (size_t i = 0; i < std::size(kProfiles); ++i) {
        PanelRow *row = body()->addChild<PanelRow>();
        row->setArtwork(panel::artwork(std::string("power-profile-") + kProfiles[i]));
        row->setText(tr(kProfileNames[i]));
        row->onClicked = [this, i] { this->services().setPowerProfile(kProfiles[i]); };
        m_rows.push_back(row);
    }
    refresh();
}

BatteryPanel::~BatteryPanel() = default;

void BatteryPanel::retranslate()
{
    setTitles(tr("Battery"), tr("Battery Settings"));
    m_heading->setText(tr("Power Mode"));
    for (size_t i = 0; i < m_rows.size(); ++i)
        m_rows[i]->setText(tr(kProfileNames[i]));
    refresh();
}

void BatteryPanel::refresh()
{
    ControlCenterServices &services = this->services();
    setTitleDetail(std::to_string(services.chargePercent()) + "%");
    m_source->setText(services.onBattery() ? tr("Power Source: Battery") : tr("Power Source: Power Adapter"));
    const std::string state = services.batteryStatus();
    m_state->setText(state);
    m_state->setVisible(!state.empty());
    m_profiles = services.powerProfiles();
    const std::string current = services.powerProfile();
    for (size_t i = 0; i < m_rows.size(); ++i) {
        m_rows[i]->setVisible(std::find(m_profiles.begin(), m_profiles.end(), kProfiles[i]) != m_profiles.end());
        // The current mode is marked by its accent badge alone.
        m_rows[i]->setActive(current == kProfiles[i]);
    }
    m_heading->setVisible(!m_profiles.empty());
    m_separator->setVisible(!m_profiles.empty());
    contentChanged();
}

double BatteryPanel::bodyHeight() const
{
    const double width = kWidth - 2 * kHorizontalPadding;
    double height = m_source->heightForWidth(width);
    if (m_state->isVisible())
        height += 3 + m_state->heightForWidth(width);
    if (m_profiles.empty())
        return height;
    // The separator, spaced like the one above the settings link.
    const double margin = std::max(0.0, kSeparatorSpacing - kSectionSpacing);
    height += kSectionSpacing + margin + 1 + margin;
    height += kSectionSpacing + m_heading->sizeHint().height;
    double rows = 0;
    int count = 0;
    for (const PanelRow *row : m_rows) {
        if (!row->isVisible())
            continue;
        rows += row->heightForWidth(kWidth);
        ++count;
    }
    if (count > 0)
        height += kSectionSpacing + rows + (count - 1) * kListSpacing;
    return height;
}

void BatteryPanel::layoutBody(double top)
{
    const double x = kHorizontalPadding;
    const double width = kWidth - 2 * kHorizontalPadding;
    m_source->setColor(panel::secondaryTextColor());
    m_state->setColor(panel::secondaryTextColor());
    m_heading->setColor(panel::secondaryTextColor());
    double y = top;
    const double sourceHeight = m_source->heightForWidth(width);
    m_source->setGeometry({x, y, width, sourceHeight});
    y += sourceHeight;
    if (m_state->isVisible()) {
        const double stateHeight = m_state->heightForWidth(width);
        m_state->setGeometry({x, y + 3, width, stateHeight});
        y += 3 + stateHeight;
    }
    if (m_profiles.empty())
        return;
    // Spaced like the separator above the settings link.
    const double margin = std::max(0.0, kSeparatorSpacing - kSectionSpacing);
    const double separator = y + kSectionSpacing + margin;
    m_separator->setGeometry({x, separator, width, 1});
    y = separator + 1 + margin + kSectionSpacing;
    m_heading->setGeometry({x, y, width, m_heading->sizeHint().height});
    y += m_heading->sizeHint().height + kSectionSpacing;
    for (PanelRow *row : m_rows) {
        if (!row->isVisible())
            continue;
        const double height = row->heightForWidth(kWidth);
        row->setGeometry({kBackgroundMargin, y, kWidth - 2 * kBackgroundMargin, height});
        y += height + kListSpacing;
    }
}

} // namespace bayu::shell
