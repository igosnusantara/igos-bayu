// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_
#define BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "base/thread_pool.h"
#include "base/timer.h"
#include "ui/view.h"
#include "ui/window.h"

namespace bayu::shell {

// World Clock card showing three user-selectable mini analog clocks.
// Each dial adapts light/dark based on that city's local time (06:00-17:59 day,
// 18:00-05:59 night). Updates every second only while active (panel open).
class WorldClockWidget : public ui::View
{
public:
    WorldClockWidget();
    ~WorldClockWidget() override;

    // Starts/stops the 1-second hand refresh timer.
    void setActive(bool active);

    double heightForWidth(double width) const override;
    ui::SizeF sizeHint() const override;

protected:
    void paint(ui::Painter &painter) override;
    bool acceptsPointer() const override { return true; }
    void pointerPress(const ui::PointerEvent &event) override;
    void pointerRelease(const ui::PointerEvent &event) override;

private:
    struct City {
        std::string name;
        std::string region;
        std::string country;
        std::string timezone;
    };

    class CityPickerContent;

    static const std::array<City, 3> &defaultCities();
    static std::vector<City> offlineMatches(const std::string &query);
    static std::vector<City> parseGeocodingJson(const std::string &json);

    void loadCities();
    void saveCities() const;
    void openCityPicker(size_t slot);
    void closeCityPicker();
    void queryChanged(const std::string &query);
    void startGeocoding();
    void resizeCityPicker();
    void selectCity(const City &city);
    void resetCities();

    std::array<City, 3> m_cities;
    base::Timer m_timer;
    base::Timer m_searchDebounce;
    std::unique_ptr<ui::Window> m_cityPicker;
    CityPickerContent *m_cityPickerContent = nullptr;
    std::string m_pendingQuery;
    size_t m_targetSlot = 0;
    int m_pressedSlot = -1;
    uint64_t m_searchGeneration = 0;
    base::Job m_searchJob;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace bayu::shell

#endif // BAYU_SHELL_NOTIFICATION_WORLD_CLOCK_WIDGET_H_
