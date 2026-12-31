// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_
#define BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_

#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "base/thread_pool.h"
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
    };

    struct WeatherData {
        bool valid = false;
        std::string city = "Jakarta";
        double currentTempC = 0.0;
        int currentCode = 0;
        double highTempC = 0.0;
        double lowTempC = 0.0;
        std::vector<HourlyEntry> hourly; // next 6 hours
        std::time_t fetchedAt = 0;
    };

    WeatherWidget();
    ~WeatherWidget() override;

    void setLocation(const std::string &city, double lat, double lon, const std::string &timezone);
    const std::string &city() const { return m_city; }

    // Triggers a refresh if cache is older than 30 minutes (or forced).
    void refreshIfNeeded(bool force = false);

    double heightForWidth(double width) const override;
    ui::SizeF sizeHint() const override;

protected:
    void paint(ui::Painter &painter) override;

private:
    static std::string cachePath();
    static bool loadCache(const std::string &path, WeatherData &out);
    static void saveCache(const std::string &path, const std::string &json);
    static bool parseOpenMeteoJson(const std::string &json, const std::string &city, WeatherData &out);
    static const char *conditionText(int code);
    static const char *conditionIcon(int code);

    void startAsyncFetch();

    std::string m_city = "Jakarta";
    double m_lat = -6.2088;
    double m_lon = 106.8456;
    std::string m_timezone = "Asia%2FJakarta";

    WeatherData m_data;
    bool m_fetching = false;
    bool m_offline = false;
    base::Job m_fetchJob;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace bayu::shell

#endif // BAYU_SHELL_NOTIFICATION_WEATHER_WIDGET_H_
