// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/weather_widget.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <mutex>

#include <curl/curl.h>
#include "toolkit/compositor_colors.h"
#include "ui/painter.h"
#include "shell/common/paint_text.h"
#include "ui/theme.h"

namespace bayu::shell {

namespace {

constexpr double kCardRadius = 18.0;
constexpr double kPadding = 14.0;
constexpr double kCardHeight = 148.0;
constexpr std::time_t kCacheMaxAgeSec = 30 * 60; // 30 minutes

ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

// Minimal JSON helpers tailored to Open-Meteo's flat numeric/array response.
bool findJsonNumber(const std::string &json, const std::string &section, const std::string &key, double &out)
{
    size_t start = 0;
    if (!section.empty()) {
        const size_t secPos = json.find("\"" + section + "\"");
        if (secPos == std::string::npos)
            return false;
        start = json.find('{', secPos);
        if (start == std::string::npos)
            return false;
    }
    const size_t keyPos = json.find("\"" + key + "\"", start);
    if (keyPos == std::string::npos)
        return false;
    const size_t colon = json.find(':', keyPos);
    if (colon == std::string::npos)
        return false;
    const char *p = json.c_str() + colon + 1;
    while (*p == ' ' || *p == '\t' || *p == '\n')
        ++p;
    char *end = nullptr;
    const double val = std::strtod(p, &end);
    if (end == p)
        return false;
    out = val;
    return true;
}

bool findJsonArrayNumbers(const std::string &json, const std::string &section, const std::string &key,
                          std::vector<double> &out, size_t maxItems)
{
    const size_t secPos = json.find("\"" + section + "\"");
    if (secPos == std::string::npos)
        return false;
    const size_t brace = json.find('{', secPos);
    if (brace == std::string::npos)
        return false;
    const size_t keyPos = json.find("\"" + key + "\"", brace);
    if (keyPos == std::string::npos)
        return false;
    const size_t arrStart = json.find('[', keyPos);
    const size_t arrEnd = arrStart == std::string::npos ? std::string::npos : json.find(']', arrStart);
    if (arrStart == std::string::npos || arrEnd == std::string::npos)
        return false;
    out.clear();
    const char *p = json.c_str() + arrStart + 1;
    const char *limit = json.c_str() + arrEnd;
    while (p < limit && out.size() < maxItems) {
        while (p < limit && (*p == ' ' || *p == '\t' || *p == '\n' || *p == ','))
            ++p;
        char *end = nullptr;
        const double val = std::strtod(p, &end);
        if (end == p)
            break;
        out.push_back(val);
        p = end;
    }
    return !out.empty();
}

bool findJsonArrayStrings(const std::string &json, const std::string &section, const std::string &key,
                          std::vector<std::string> &out, size_t maxItems)
{
    const size_t secPos = json.find("\"" + section + "\"");
    if (secPos == std::string::npos)
        return false;
    const size_t brace = json.find('{', secPos);
    if (brace == std::string::npos)
        return false;
    const size_t keyPos = json.find("\"" + key + "\"", brace);
    if (keyPos == std::string::npos)
        return false;
    const size_t arrStart = json.find('[', keyPos);
    const size_t arrEnd = arrStart == std::string::npos ? std::string::npos : json.find(']', arrStart);
    if (arrStart == std::string::npos || arrEnd == std::string::npos)
        return false;
    out.clear();
    size_t pos = arrStart + 1;
    while (pos < arrEnd && out.size() < maxItems) {
        const size_t q1 = json.find('"', pos);
        if (q1 == std::string::npos || q1 >= arrEnd)
            break;
        const size_t q2 = json.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 >= arrEnd)
            break;
        out.push_back(json.substr(q1 + 1, q2 - q1 - 1));
        pos = q2 + 1;
    }
    return !out.empty();
}

bool findJsonString(const std::string &json, const std::string &section, const std::string &key,
                    std::string &out)
{
    const size_t sectionPos = json.find("\"" + section + "\"");
    if (sectionPos == std::string::npos)
        return false;
    const size_t keyPos = json.find("\"" + key + "\"", sectionPos);
    const size_t colon = keyPos == std::string::npos ? std::string::npos : json.find(':', keyPos);
    const size_t start = colon == std::string::npos ? std::string::npos : json.find('"', colon + 1);
    const size_t end = start == std::string::npos ? std::string::npos : json.find('"', start + 1);
    if (start == std::string::npos || end == std::string::npos)
        return false;
    out = json.substr(start + 1, end - start - 1);
    return true;
}

size_t appendResponse(char *data, size_t size, size_t count, void *context)
{
    const size_t bytes = size * count;
    static_cast<std::string *>(context)->append(data, bytes);
    return bytes;
}

} // namespace

WeatherWidget::WeatherWidget()
{
    loadCache(cachePath(), m_data);
}

WeatherWidget::~WeatherWidget()
{
    *m_alive = false;
}

std::string WeatherWidget::cachePath()
{
    const char *xdg = std::getenv("XDG_CACHE_HOME");
    std::filesystem::path base;
    if (xdg && *xdg) {
        base = xdg;
    } else if (const char *home = std::getenv("HOME")) {
        base = std::filesystem::path(home) / ".cache";
    } else {
        return "/tmp/bayu_weather_cache.json";
    }
    return (base / "bayu" / "weather_cache.json").string();
}

bool WeatherWidget::loadCache(const std::string &path, WeatherData &out)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
        return false;
    std::ifstream file(path);
    if (!file.is_open())
        return false;
    std::stringstream ss;
    ss << file.rdbuf();
    const std::string json = ss.str();
    if (json.empty())
        return false;
    if (!parseOpenMeteoJson(json, out.city, out))
        return false;
    const auto ftime = std::filesystem::last_write_time(path, ec);
    if (!ec) {
        const auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
        out.fetchedAt = std::chrono::system_clock::to_time_t(sctp);
    }
    return true;
}

void WeatherWidget::saveCache(const std::string &path, const std::string &json)
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream file(path, std::ios::trunc);
    if (file.is_open())
        file << json;
}

bool WeatherWidget::parseOpenMeteoJson(const std::string &json, const std::string &city, WeatherData &out)
{
    double curTemp = 0.0;
    double curCode = 0.0;
    if (!findJsonNumber(json, "current", "temperature_2m", curTemp))
        return false;
    findJsonNumber(json, "current", "weather_code", curCode);

    std::vector<double> highs, lows;
    findJsonArrayNumbers(json, "daily", "temperature_2m_max", highs, 1);
    findJsonArrayNumbers(json, "daily", "temperature_2m_min", lows, 1);

    std::vector<std::string> times;
    std::vector<double> temps, codes;
    findJsonArrayStrings(json, "hourly", "time", times, 48);
    findJsonArrayNumbers(json, "hourly", "temperature_2m", temps, 48);
    findJsonArrayNumbers(json, "hourly", "weather_code", codes, 48);

    out.valid = true;
    out.city = city;
    out.currentTempC = curTemp;
    out.currentCode = int(std::round(curCode));
    out.highTempC = highs.empty() ? curTemp : highs[0];
    out.lowTempC = lows.empty() ? curTemp : lows[0];
    out.hourly.clear();

    // The response's local ISO time gives the correct index in the requested
    // location's timezone, regardless of the desktop's timezone.
    std::string currentTime;
    findJsonString(json, "current", "time", currentTime);

    const size_t count = std::min({times.size(), temps.size(), codes.size()});
    size_t startHour = 0;
    while (startHour < count && !currentTime.empty() && times[startHour] <= currentTime)
        ++startHour;
    for (size_t i = startHour; i < count && out.hourly.size() < 6; ++i) {
        HourlyEntry entry;
        const size_t tPos = times[i].find('T');
        entry.label = (tPos != std::string::npos && times[i].size() >= tPos + 6)
            ? times[i].substr(tPos + 1, 5)
            : times[i];
        entry.tempC = temps[i];
        entry.weatherCode = int(std::round(codes[i]));
        out.hourly.push_back(std::move(entry));
    }
    if (out.hourly.empty() && currentTime.empty()) {
        for (size_t i = 0; i < count && out.hourly.size() < 6; ++i) {
            HourlyEntry entry;
            const size_t tPos = times[i].find('T');
            entry.label = (tPos != std::string::npos && times[i].size() >= tPos + 6)
                ? times[i].substr(tPos + 1, 5)
                : times[i];
            entry.tempC = temps[i];
            entry.weatherCode = int(std::round(codes[i]));
            out.hourly.push_back(std::move(entry));
        }
    }
    return true;
}

const char *WeatherWidget::conditionText(int code)
{
    if (code == 0)
        return "Cerah";
    if (code <= 2)
        return "Cerah Berawan";
    if (code == 3)
        return "Berawan";
    if (code == 45 || code == 48)
        return "Berkabut";
    if (code >= 51 && code <= 57)
        return "Gerimis";
    if (code >= 61 && code <= 67)
        return "Hujan";
    if (code >= 71 && code <= 77)
        return "Salju";
    if (code >= 80 && code <= 82)
        return "Hujan Lebat";
    if (code >= 95)
        return "Badai Petir";
    return "Berawan";
}

const char *WeatherWidget::conditionIcon(int code)
{
    if (code == 0)
        return "☀";
    if (code <= 2)
        return "⛅";
    if (code == 3)
        return "☁";
    if (code == 45 || code == 48)
        return "🌫";
    if (code >= 51 && code <= 67)
        return "🌧";
    if (code >= 71 && code <= 77)
        return "❄";
    if (code >= 80 && code <= 82)
        return "🌦";
    if (code >= 95)
        return "⛈";
    return "☁";
}

void WeatherWidget::setLocation(const std::string &city, double lat, double lon, const std::string &timezone)
{
    m_city = city;
    m_lat = lat;
    m_lon = lon;
    m_timezone = timezone;
    refreshIfNeeded(true);
}

void WeatherWidget::refreshIfNeeded(bool force)
{
    if (m_fetching)
        return;
    const std::time_t now = std::time(nullptr);
    if (!force && m_data.valid && (now - m_data.fetchedAt) < kCacheMaxAgeSec)
        return;
    startAsyncFetch();
}

void WeatherWidget::startAsyncFetch()
{
    m_fetching = true;
    const std::string city = m_city;
    const std::string path = cachePath();
    char url[512];
    std::snprintf(url, sizeof(url),
                  "https://api.open-meteo.com/v1/forecast?"
                  "latitude=%.4f&longitude=%.4f"
                  "&current=temperature_2m,weather_code"
                  "&hourly=temperature_2m,weather_code"
                  "&daily=temperature_2m_max,temperature_2m_min"
                  "&timezone=%s",
                  m_lat, m_lon, m_timezone.c_str());
    auto alive = m_alive;
    m_fetchJob = base::runInThread(
            [url = std::string(url), path] {
                static std::once_flag curlInit;
                std::call_once(curlInit, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
                std::string response;
                CURL *curl = curl_easy_init();
                if (!curl)
                    return response;
                curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendResponse);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
                curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
                curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
                curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
                curl_easy_setopt(curl, CURLOPT_USERAGENT, "BAYU-Desktop/0.3");
                const CURLcode result = curl_easy_perform(curl);
                long status = 0;
                curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
                curl_easy_cleanup(curl);
                if (result != CURLE_OK || status < 200 || status >= 300)
                    response.clear();
                if (!response.empty())
                    WeatherWidget::saveCache(path, response);
                return response;
            },
            [this, alive, city](std::string response) {
                if (!*alive)
                    return;
                m_fetching = false;
                WeatherData parsed;
                if (!response.empty() && parseOpenMeteoJson(response, city, parsed)) {
                    parsed.fetchedAt = std::time(nullptr);
                    m_data = parsed;
                    m_offline = false;
                } else {
                    m_offline = !m_data.valid;
                }
                requestPaint();
            });
}

double WeatherWidget::heightForWidth(double) const
{
    return kCardHeight;
}

ui::SizeF WeatherWidget::sizeHint() const
{
    return {356.0, kCardHeight};
}

void WeatherWidget::paint(ui::Painter &painter)
{
    const ui::Theme &theme = ui::Theme::current();
    const ui::RectF rect = localRect();
    if (rect.width <= 0 || rect.height <= 0)
        return;

    painter.drawRoundedRect(rect, {kCardRadius, 0, ui::themeCorners()}, cardBg());

    const ui::Color textColor = theme.text;
    const ui::Color mutedColor = ui::Color {textColor.r, textColor.g, textColor.b, uint8_t(textColor.a * 0.60)};
    const ui::Color divColor = theme.darkMode ? ui::Color {255, 255, 255, 24} : ui::Color {0, 0, 0, 20};

    if (!m_data.valid) {
        paintText(painter, {kPadding, kPadding, rect.width - kPadding * 2, 22}, m_city, textColor, 13.5, 700,
                         ui::Label::TextAlignment::Left);
        const char *msg = m_fetching ? "Memuat cuaca..." : "Offline / Weather unavailable";
        paintText(painter, {kPadding, kPadding + 28, rect.width - kPadding * 2, rect.height - kPadding * 2 - 28},
                         msg, mutedColor, 12.0, 500, ui::Label::TextAlignment::Center);
        return;
    }

    // Top section: City + Condition (left) and large temp (right)
    const std::string curTempStr = std::to_string(int(std::round(m_data.currentTempC))) + "°C";
    const std::string condLine = std::string(conditionIcon(m_data.currentCode)) + " " + conditionText(m_data.currentCode);
    char hlBuf[64];
    std::snprintf(hlBuf, sizeof(hlBuf), "H:%d°  L:%d°",
                  int(std::round(m_data.highTempC)), int(std::round(m_data.lowTempC)));

    paintText(painter, {kPadding, kPadding, 190, 22}, m_data.city, textColor, 14.0, 700, ui::Label::TextAlignment::Left);
    paintText(painter, {kPadding, kPadding + 22, 200, 18}, condLine, mutedColor, 11.5, 500, ui::Label::TextAlignment::Left);
    paintText(painter, {kPadding, kPadding + 41, 200, 16}, hlBuf, mutedColor, 11.0, 500, ui::Label::TextAlignment::Left);

    paintText(painter, {rect.width - kPadding - 120, kPadding + 4, 120, 48}, curTempStr, textColor, 32.0, 600,
                     ui::Label::TextAlignment::Right);

    // Subtle divider
    const double divY = kPadding + 64.0;
    painter.drawRoundedRect({kPadding, divY, rect.width - kPadding * 2, 1.0}, {0.5, 0, ui::Corners::Circular}, divColor);

    // Bottom section: 6-hour forecast
    const int n = int(m_data.hourly.size());
    if (n > 0) {
        const double colW = (rect.width - kPadding * 2) / double(n);
        const double rowY = divY + 8.0;
        for (int i = 0; i < n; ++i) {
            const auto &h = m_data.hourly[size_t(i)];
            const double x = kPadding + i * colW;
            const std::string tStr = std::to_string(int(std::round(h.tempC))) + "°";
            paintText(painter, {x, rowY, colW, 14}, h.label, mutedColor, 10.0, 500, ui::Label::TextAlignment::Center);
            paintText(painter, {x, rowY + 15, colW, 18}, conditionIcon(h.weatherCode), textColor, 12.0, 400,
                             ui::Label::TextAlignment::Center);
            paintText(painter, {x, rowY + 34, colW, 16}, tStr, textColor, 11.5, 600, ui::Label::TextAlignment::Center);
        }
    }
}

} // namespace bayu::shell
