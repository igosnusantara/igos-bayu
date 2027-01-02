// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_
#define BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_

#include <ctime>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "base/thread_pool.h"
#include "base/timer.h"
#include "ui/view.h"

namespace bayu::shell {

// Weather card using Open-Meteo (free, no API key), Celsius (°C), default Jakarta.
// Fetches asynchronously off the compositor thread with a 5 s timeout, caches
// locally for 30 minutes, and falls back gracefully when offline.
class WeatherWidget : public ui::View
{
public:
    struct HourlyEntry {
        std::string label; // e.g. "02:00"
        double tempC = 0.0;
        int weatherCode = 0;
        bool isDay = true;
    };

    struct WeatherData {
        bool valid = false;
        std::string city = "Jakarta";
        double currentTempC = 0.0;
        int currentCode = 0;
        bool isDay = true;
        double highTempC = 0.0;
        double lowTempC = 0.0;
        std::vector<HourlyEntry> hourly; // next 6 hours
        std::time_t fetchedAt = 0;
    };

    WeatherWidget();
    ~WeatherWidget() override;

    // The last configured or automatically detected location, available
    // without creating a weather card or performing a network request.
    static std::string configuredCity();

    void setLocation(const std::string &city, double lat, double lon, const std::string &timezone);
    const std::string &city() const { return m_city; }

    // Triggers a refresh if cache is older than 30 minutes (or forced).
    void refreshIfNeeded(bool force = false);

    double heightForWidth(double width) const override;
    ui::SizeF sizeHint() const override;

protected:
    void paint(ui::Painter &painter) override;

private:
    struct Location {
        std::string city;
        std::string region;
        std::string country;
        std::string timezone;
        double latitude = 0.0;
        double longitude = 0.0;
    };

    class LocationPickerContent;

    static std::string cachePath();
    static std::string locationPath();
    static bool loadCache(const std::string &path, double latitude, double longitude, WeatherData &out);
    static void saveCache(const std::string &path, const std::string &json);
    static bool parseOpenMeteoJson(const std::string &json, const std::string &city, WeatherData &out);
    static bool parseIpLocation(const std::string &json, Location &out);
    static std::vector<Location> parseGeocodingJson(const std::string &json);
    static const char *conditionText(int code);
    static const char *conditionIcon(int code, bool isDay = true);

    void loadLocation();
    void saveLocation() const;
    void detectLocation();
    void useAutomaticLocation();
    void selectLocation(const Location &location);
    void queryChanged(const std::string &query);
    void startGeocoding();
    void resizeLocationPicker();
    void closeLocationPicker();
    void openLocationPicker();
    void startAsyncFetch();

    std::string m_city = "Jakarta";
    std::string m_region;
    std::string m_country = "Indonesia";
    double m_lat = -6.2088;
    double m_lon = 106.8456;
    std::string m_timezone = "Asia/Jakarta";
    bool m_manualLocation = false;
    bool m_autoDetecting = false;
    bool m_locationPressed = false;
    std::string m_pendingQuery;
    uint64_t m_searchGeneration = 0;
    uint64_t m_locationGeneration = 0;
    uint64_t m_fetchGeneration = 0;

    WeatherData m_data;
    bool m_fetching = false;
    bool m_offline = false;
    std::unique_ptr<ui::Window> m_locationPicker;
    LocationPickerContent *m_locationPickerContent = nullptr;
    base::Timer m_searchDebounce;
    base::Job m_locationJob;
    base::Job m_searchJob;
    base::Job m_fetchJob;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

protected:
    bool acceptsPointer() const override { return true; }
    void pointerPress(const ui::PointerEvent &event) override;
    void pointerRelease(const ui::PointerEvent &event) override;
};

} // namespace bayu::shell

#endif // BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_
