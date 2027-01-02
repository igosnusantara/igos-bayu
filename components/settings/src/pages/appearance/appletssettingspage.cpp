// SPDX-FileCopyrightText: 2027 IGOS Nusantara
// SPDX-License-Identifier: BSD-3-Clause

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base/i18n.h"
#include "pages/dock/docksettings.h"
#include "ui/segmented_control.h"
#include "widgets/card.h"
#include "widgets/iconbutton.h"
#include "widgets/listrow.h"
#include "widgets/standardbutton.h"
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
        m_card = card;
        const auto makeRow = [this, card](const std::string& id, const char* label) {
            SwitchRow* row = card->addChild<SwitchRow>(tr(label));
            row->setName("applet:" + id);
            row->setChecked(m_settings.appletEnabled(id));
            row->onToggled = [this, id](bool checked) { m_settings.setAppletEnabled(id, checked); };
            IconButton* up = row->addContent<IconButton>("chevron-up", 16);
            up->setName("applet:" + id + ":up");
            up->onClicked = [this, id] { moveApplet(id, -1); };
            IconButton* down = row->addContent<IconButton>("chevron-down", 16);
            down->setName("applet:" + id + ":down");
            down->onClicked = [this, id] { moveApplet(id, 1); };
            m_rows[id] = row;
            m_up[id] = up;
            m_down[id] = down;
            return row;
        };
        SwitchRow* networkSpeed = makeRow("network-speed", "Network Speed");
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
        makeRow("system-stats", "System Stats");
        makeRow("clipboard", "Clipboard");
        makeRow("caffeine", "Caffeine");
        const std::vector<std::string> defaults = defaultOrder();
        for (const std::string& id : m_settings.appletOrder()) {
            if (std::find(defaults.begin(), defaults.end(), id) != defaults.end()
                && std::find(m_order.begin(), m_order.end(), id) == m_order.end())
                m_order.push_back(id);
        }
        for (const std::string& id : defaults) {
            if (std::find(m_order.begin(), m_order.end(), id) == m_order.end()) m_order.push_back(id);
        }
        if (m_order != m_settings.appletOrder()) m_settings.setAppletOrder(m_order);
        reorderRows();
        RowLayout* footer = content()->addChild<RowLayout>();
        footer->setLayoutHints({.alignment = Alignment::End});
        m_resetOrder = footer->addChild<StandardButton>(tr("Reset Order"));
        m_resetOrder->onClicked = [this] {
            m_order = defaultOrder();
            m_settings.setAppletOrder(m_order);
            reorderRows();
        };
        updateOrderControls();
    }

private:
    static std::vector<std::string> defaultOrder()
    {
        return {"network-speed", "system-stats", "clipboard", "caffeine"};
    }

    void moveApplet(const std::string& id, int delta)
    {
        const auto found = std::find(m_order.begin(), m_order.end(), id);
        if (found == m_order.end()) return;
        const auto index = std::distance(m_order.begin(), found);
        const auto next = index + delta;
        if (next < 0 || next >= std::ptrdiff_t(m_order.size())) return;
        std::swap(m_order[size_t(index)], m_order[size_t(next)]);
        m_settings.setAppletOrder(m_order);
        reorderRows();
    }

    void reorderRows()
    {
        for (size_t i = 0; i < m_order.size(); ++i) {
            const auto& children = m_card->children();
            if (i >= children.size()) break;
            View* position = children[i].get();
            SwitchRow* wanted = m_rows[m_order[i]];
            if (position != wanted) m_card->moveChildBefore(wanted, position);
        }
        updateOrderControls();
    }

    void updateOrderControls()
    {
        for (size_t i = 0; i < m_order.size(); ++i) {
            m_up[m_order[i]]->setEnabled(i > 0);
            m_down[m_order[i]]->setEnabled(i + 1 < m_order.size());
        }
        if (m_resetOrder) m_resetOrder->setEnabled(m_order != defaultOrder());
    }

    DockSettings m_settings;
    Card* m_card = nullptr;
    std::map<std::string, SwitchRow*> m_rows;
    std::map<std::string, IconButton*> m_up;
    std::map<std::string, IconButton*> m_down;
    std::vector<std::string> m_order;
    StandardButton* m_resetOrder = nullptr;
};

} // namespace

static const PageRegistration registration("applets", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<AppletsPage>(window);
});

} // namespace settings
