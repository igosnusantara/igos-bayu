// SPDX-FileCopyrightText: 2027 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "base/i18n.h"
#include "pages/dock/docksettings.h"
#include "ui/segmented_control.h"
#include "widgets/card.h"
#include "widgets/imageselectionitem.h"
#include "widgets/metrics.h"
#include "widgets/picture.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace bayu::ui;
using bayu::i18n::tr;

namespace settings {

namespace {

class DockSettingsPage final : public Page
{
public:
    explicit DockSettingsPage(SettingsWindow& window)
        : Page(window, tr("Dock Settings"))
    {
        Section* position = content()->addChild<Section>(tr("Position on screen"));
        Card* positions = position->addChild<Card>();
        RowLayout* tiles = positions->addChild<RowLayout>();
        tiles->setSpacing(metrics::tileSpacing);
        const char* const names[] = {tr("Left"), tr("Bottom"), tr("Right")};
        const char* const pictures[] = {"images/dock_left.svg", "images/dock_bottom.svg", "images/dock_right.svg"};
        for (int i = 0; i < 3; ++i) {
            ImageSelectionItem* tile = tiles->addChild<ImageSelectionItem>(dataPath(pictures[i]), names[i], SizeF{80, 80});
            tile->onClicked = [this, i] {
                m_settings.setDirection(i);
                updateDirection();
            };
            m_directions.push_back(tile);
        }

        Card* sizeCard = content()->addChild<Card>(Card::Style::List);
        SliderRow* size = sizeCard->addChild<SliderRow>(tr("Size"));
        size->setName("dock:size");
        size->setCaptions(tr("Small"), tr("Huge"));
        size->setRange(32, 128);
        size->setStepSize(1);
        size->setValue(m_settings.iconSize());
        size->onMoved = [this, size](double value) {
            m_settings.setIconSize(int(std::round(value)));
            size->setValue(m_settings.iconSize());
        };

        Section* display = content()->addChild<Section>(tr("Display mode"));
        auto* visibility = display->addChild<SegmentedControl>(
                std::vector<std::string>{tr("Always show"), tr("Always hide"), tr("Smart hide")});
        visibility->setLayoutHints({.fillWidth = true});
        visibility->setCurrentIndex(m_settings.visibility());
        visibility->onCurrentChanged = [this](int index) { m_settings.setVisibility(index); };

        Card* minimized = content()->addChild<Card>(Card::Style::List);
        SwitchRow* area = minimized->addChild<SwitchRow>(tr("Minimized windows area"));
        area->setChecked(m_settings.minimizedArea());
        area->onToggled = [this](bool checked) { m_settings.setMinimizedArea(checked); };
        updateDirection();
    }

private:
    void updateDirection()
    {
        for (size_t i = 0; i < m_directions.size(); ++i)
            m_directions[i]->setChecked(m_settings.direction() == int(i));
    }

    DockSettings m_settings;
    std::vector<ImageSelectionItem*> m_directions;
};

} // namespace

static const PageRegistration registration("docksettings", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<DockSettingsPage>(window);
});

} // namespace settings
