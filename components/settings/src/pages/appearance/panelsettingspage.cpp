// SPDX-FileCopyrightText: 2027 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "base/i18n.h"
#include "pages/dock/docksettings.h"
#include "ui/segmented_control.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/sections.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace bayu::ui;
using bayu::i18n::tr;

namespace settings {

namespace {

class PanelSettingsPage final : public Page
{
public:
    explicit PanelSettingsPage(SettingsWindow& window)
        : Page(window, tr("Panel Settings"))
    {
        Card* card = content()->addChild<Card>(Card::Style::List);
        SwitchRow* floating = card->addChild<SwitchRow>(tr("Float when no window is open"));
        floating->setName("panel:floating");
        floating->setChecked(m_settings.panelFloating());
        floating->onToggled = [this](bool checked) {
            m_settings.setPanelFloating(checked);
            updateNote();
        };

        ListRow* iconSize = card->addChild<ListRow>(tr("Icon size"));
        iconSize->setInteractive(false);
        auto* sizes = iconSize->addContent<SegmentedControl>(std::vector<std::string>{tr("Small"), tr("Medium")});
        sizes->setName("panel:icon-size");
        sizes->setLayoutHints({.preferredWidth = std::max(220.0, sizes->sizeHint().width)});
        sizes->setCurrentIndex(m_settings.panelIconSize() == 32 ? 0 : 1);
        sizes->onCurrentChanged = [this](int index) { m_settings.setPanelIconSize(index == 0 ? 32 : 36); };

        ListRow* openApps = card->addChild<ListRow>(tr("Open applications"));
        openApps->setInteractive(false);
        auto* styles = openApps->addContent<SegmentedControl>(std::vector<std::string>{tr("Icons"), tr("Titles")});
        styles->setName("panel:window-titles");
        styles->setLayoutHints({.preferredWidth = std::max(220.0, styles->sizeHint().width)});
        styles->setCurrentIndex(m_settings.panelWindowTitles() ? 1 : 0);
        styles->onCurrentChanged = [this](int index) { m_settings.setPanelWindowTitles(index == 1); };

        m_note = content()->addChild<Footnote>();
        updateNote();
    }

private:
    void updateNote()
    {
        m_note->setText(m_settings.panelFloating()
                                ? tr("The panel stands 16 px off the screen's edge with round corners while the "
                                     "desktop is empty, and lies on the edge once a window is open.")
                                : tr("The panel always lies on the bottom edge of the screen."));
    }

    DockSettings m_settings;
    Footnote* m_note = nullptr;
};

} // namespace

static const PageRegistration registration("panelsettings", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<PanelSettingsPage>(window);
});

} // namespace settings
