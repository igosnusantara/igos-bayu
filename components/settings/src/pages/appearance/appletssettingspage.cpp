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
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace bayu::ui;
using bayu::i18n::tr;

namespace settings {

namespace {

class AppletsPage final : public Page
{
public:
    explicit AppletsPage(SettingsWindow& window)
        : Page(window, tr("Applets"))
    {
        Card* card = content()->addChild<Card>(Card::Style::List);
        SwitchRow* systemStats = card->addChild<SwitchRow>(tr("System Stats"));
        systemStats->setName("applet:system-stats");
        systemStats->setChecked(m_settings.appletEnabled("system-stats"));
        systemStats->onToggled = [this](bool checked) { m_settings.setAppletEnabled("system-stats", checked); };

        SwitchRow* networkSpeed = card->addChild<SwitchRow>(tr("Network Speed"));
        networkSpeed->setName("applet:network-speed");
        auto* intervals = networkSpeed->addContent<SegmentedControl>(std::vector<std::string>{"1 s", "2 s"});
        intervals->setName("applet:network-speed:interval");
        intervals->setLayoutHints({.preferredWidth = std::max(110.0, intervals->sizeHint().width)});
        intervals->setCurrentIndex(m_settings.networkSpeedIntervalMs() >= 2000 ? 1 : 0);
        intervals->setVisible(m_settings.networkSpeedEnabled());
        intervals->onCurrentChanged = [this](int index) {
            m_settings.setNetworkSpeedIntervalMs(index == 1 ? 2000 : 1000);
        };
        networkSpeed->setChecked(m_settings.networkSpeedEnabled());
        networkSpeed->onToggled = [this, intervals](bool checked) {
            m_settings.setNetworkSpeedEnabled(checked);
            intervals->setVisible(checked);
        };

        SwitchRow* clipboard = card->addChild<SwitchRow>(tr("Clipboard"));
        clipboard->setName("applet:clipboard");
        clipboard->setChecked(m_settings.appletEnabled("clipboard"));
        clipboard->onToggled = [this](bool checked) { m_settings.setAppletEnabled("clipboard", checked); };

        SwitchRow* caffeine = card->addChild<SwitchRow>(tr("Caffeine"));
        caffeine->setName("applet:caffeine");
        caffeine->setChecked(m_settings.appletEnabled("caffeine"));
        caffeine->onToggled = [this](bool checked) { m_settings.setAppletEnabled("caffeine", checked); };
    }

private:
    DockSettings m_settings;
};

} // namespace

static const PageRegistration registration("applets", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<AppletsPage>(window);
});

} // namespace settings
