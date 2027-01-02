// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/weather_widget.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <mutex>
#include <utility>

#include <curl/curl.h>
#include "base/i18n.h"
#include "shell/notification/notification_controls.h"
#include "toolkit/compositor_colors.h"
#include "ui/embedded_window.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_field.h"
#include "ui/window.h"
#include "shell/common/paint_text.h"
#include "ui/theme.h"

using bayu::i18n::tr;

namespace bayu::shell {

namespace {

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

bool stringField(const std::string &json, const std::string &key, std::string &out)
{
    const size_t keyPos = json.find("\"" + key + "\"");
    const size_t colon = keyPos == std::string::npos ? std::string::npos : json.find(':', keyPos);
    if (colon == std::string::npos)
        return false;
    size_t start = colon + 1;
    while (start < json.size() && std::isspace(static_cast<unsigned char>(json[start])))
        ++start;
    if (start >= json.size() || json[start] != '"')
        return false;
    std::string value;
    bool escaped = false;
    for (size_t pos = start + 1; pos < json.size(); ++pos) {
        const char ch = json[pos];
        if (escaped) {
            switch (ch) {
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            default: value.push_back(ch); break;
            }
            escaped = false;
        } else if (ch == '\\') {
            escaped = true;
        } else if (ch == '"') {
            out = std::move(value);
            return true;
        } else {
            value.push_back(ch);
        }
    }
    return false;
}

bool numberField(const std::string &json, const std::string &key, double &out)
{
    const size_t keyPos = json.find("\"" + key + "\"");
    const size_t colon = keyPos == std::string::npos ? std::string::npos : json.find(':', keyPos);
    if (colon == std::string::npos)
        return false;
    const char *begin = json.c_str() + colon + 1;
    while (*begin == ' ' || *begin == '\t' || *begin == '\n' || *begin == '\r')
        ++begin;
    char *end = nullptr;
    const double value = std::strtod(begin, &end);
    if (end == begin)
        return false;
    out = value;
    return true;
}

bool jsonTrueField(const std::string &json, const std::string &key)
{
    const size_t keyPos = json.find("\"" + key + "\"");
    const size_t colon = keyPos == std::string::npos ? std::string::npos : json.find(':', keyPos);
    if (colon == std::string::npos)
        return false;
    size_t value = colon + 1;
    while (value < json.size() && std::isspace(static_cast<unsigned char>(json[value])))
        ++value;
    return json.compare(value, 4, "true") == 0;
}

std::string trim(std::string value)
{
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::string urlEncode(const std::string &value)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (const unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')
            || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            encoded.push_back(char(ch));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[ch >> 4]);
            encoded.push_back(hex[ch & 0x0f]);
        }
    }
    return encoded;
}

std::string resultLabel(const std::string &city, const std::string &region, const std::string &country)
{
    std::string label = city;
    if (!region.empty())
        label += ", " + region;
    if (!country.empty())
        label += ", " + country;
    return label;
}

size_t appendResponse(char *data, size_t size, size_t count, void *context)
{
    const size_t bytes = size * count;
    static_cast<std::string *>(context)->append(data, bytes);
    return bytes;
}

std::string httpGet(const std::string &url, long timeoutMs)
{
    static std::once_flag curlInit;
    std::call_once(curlInit, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    std::string response;
    CURL *curl = curl_easy_init();
    if (!curl)
        return response;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendResponse);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, timeoutMs);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeoutMs);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "BAYU-Desktop/0.3");
    const CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK || status < 200 || status >= 300)
        response.clear();
    return response;
}

} // namespace

class WeatherWidget::LocationPickerContent final : public ui::View
{
public:
    explicit LocationPickerContent(WeatherWidget *owner)
        : m_owner(owner)
    {
        m_title = addChild<ui::Label>(tr("Weather location"));
        m_title->setWeight(650);
        m_field = addChild<ui::TextField>();
        m_field->setPlaceholder(tr("Search city worldwide"));
        m_field->setSelectByMouse(true);
        m_field->onTextChanged = [this] { m_owner->queryChanged(m_field->text()); };
        m_status = addChild<ui::Label>(tr("Search by city name"));
        m_status->setElide(ui::Label::Elide::Right);

        for (size_t i = 0; i < 8; ++i) {
            auto *button = addChild<PillButton>(std::string());
            button->setVisible(false);
            button->onClicked = [this, i] {
                if (i < m_results.size())
                    m_owner->selectLocation(m_results[i]);
            };
            m_resultsButtons.push_back(button);
        }
        m_auto = addChild<PillButton>(tr("Use Auto Location"));
        m_auto->onClicked = [this] { m_owner->useAutomaticLocation(); };
        m_close = addChild<PillButton>(tr("Close"));
        m_close->onClicked = [this] { m_owner->closeLocationPicker(); };
    }

    void setStatus(std::string status)
    {
        m_status->setText(std::move(status));
        m_status->setVisible(true);
        requestLayout();
    }

    void focusSearch() { m_field->setFocus(); }

    void setResults(std::vector<Location> results)
    {
        m_results = std::move(results);
        for (size_t i = 0; i < m_resultsButtons.size(); ++i) {
            const bool visible = i < m_results.size();
            m_resultsButtons[i]->setVisible(visible);
            if (visible) {
                m_resultsButtons[i]->setText(resultLabel(m_results[i].city, m_results[i].region,
                                                          m_results[i].country));
            }
        }
        m_status->setVisible(m_results.empty());
        requestLayout();
        m_owner->resizeLocationPicker();
    }

    ui::SizeF sizeHint() const override
    {
        return {360, 150 + 32 * double(m_results.size())};
    }

protected:
    void layout() override
    {
        constexpr double inset = 12;
        const double width = std::max(0.0, geometry().width - inset * 2);
        m_title->setGeometry({inset, 10, width, 22});
        m_field->setGeometry({inset, 38, width, 32});
        m_status->setGeometry({inset, 76, width, 18});
        for (size_t i = 0; i < m_resultsButtons.size(); ++i) {
            m_resultsButtons[i]->setGeometry({inset, 98 + 32 * double(i), width, 28});
        }
        const double y = 100 + 32 * double(m_results.size());
        const double half = (width - 8) / 2;
        m_auto->setGeometry({inset, y, half, 28});
        m_close->setGeometry({inset + half + 8, y, half, 28});
    }

    void paint(ui::Painter &painter) override
    {
        painter.drawRoundedRect(localRect(), {toolkit::BayuSurfaceTokens::current().innerRadius, 0,
                                             ui::themeCorners()}, cardBg());
    }

private:
    WeatherWidget *m_owner;
    ui::Label *m_title = nullptr;
    ui::TextField *m_field = nullptr;
    ui::Label *m_status = nullptr;
    std::vector<PillButton *> m_resultsButtons;
    std::vector<Location> m_results;
    PillButton *m_auto = nullptr;
    PillButton *m_close = nullptr;
};

WeatherWidget::WeatherWidget()
{
    m_searchDebounce.setSingleShot(true);
    m_searchDebounce.setInterval(std::chrono::milliseconds(350));
    m_searchDebounce.onTimeout = [this] { startGeocoding(); };
    loadLocation();
    m_data.city = m_city;
    loadCache(cachePath(), m_lat, m_lon, m_data);
    if (!m_manualLocation)
        detectLocation();
}

WeatherWidget::~WeatherWidget()
{
    *m_alive = false;
    m_searchDebounce.stop();
    m_locationJob.cancel();
    m_searchJob.cancel();
    m_fetchJob.cancel();
    m_locationPicker.reset();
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

std::string WeatherWidget::locationPath()
{
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    std::filesystem::path base;
    if (xdg && *xdg) {
        base = xdg;
    } else if (const char *home = std::getenv("HOME")) {
        base = std::filesystem::path(home) / ".config";
    } else {
        return "/tmp/bayu_weather_location.conf";
    }
    return (base / "bayu" / "weather_location.conf").string();
}

std::string WeatherWidget::configuredCity()
{
    std::ifstream file(locationPath());
    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("city=", 0) == 0 && line.size() > 5)
            return line.substr(5);
    }
    return "Jakarta";
}

void WeatherWidget::loadLocation()
{
    std::ifstream file(locationPath());
    std::string line;
    Location stored;
    bool hasCity = false;
    bool hasLatitude = false;
    bool hasLongitude = false;
    while (std::getline(file, line)) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);
        if (key == "manual_location")
            m_manualLocation = value == "1" || value == "true";
        else if (key == "city") {
            stored.city = value;
            hasCity = !value.empty();
        } else if (key == "region")
            stored.region = value;
        else if (key == "country")
            stored.country = value;
        else if (key == "timezone")
            stored.timezone = value;
        else if (key == "lat") {
            stored.latitude = std::strtod(value.c_str(), nullptr);
            hasLatitude = true;
        } else if (key == "lon") {
            stored.longitude = std::strtod(value.c_str(), nullptr);
            hasLongitude = true;
        }
    }

    if (!hasCity || !hasLatitude || !hasLongitude || !std::isfinite(stored.latitude)
        || !std::isfinite(stored.longitude) || stored.latitude < -90 || stored.latitude > 90
        || stored.longitude < -180 || stored.longitude > 180) {
        if (m_manualLocation)
            m_manualLocation = false;
        return;
    }
    m_city = stored.city;
    m_region = stored.region;
    m_country = stored.country;
    m_lat = stored.latitude;
    m_lon = stored.longitude;
    m_timezone = stored.timezone.empty() ? "auto" : stored.timezone;
}

void WeatherWidget::saveLocation() const
{
    const std::string path = locationPath();
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::ofstream file(path, std::ios::trunc);
    if (!file.is_open())
        return;
    file << "manual_location=" << (m_manualLocation ? "1" : "0") << '\n'
         << "city=" << m_city << '\n'
         << "region=" << m_region << '\n'
         << "country=" << m_country << '\n'
         << "lat=" << std::setprecision(12) << m_lat << '\n'
         << "lon=" << std::setprecision(12) << m_lon << '\n'
         << "timezone=" << m_timezone << '\n';
}

bool WeatherWidget::loadCache(const std::string &path, double latitude, double longitude, WeatherData &out)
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
    double cachedLatitude = 0.0;
    double cachedLongitude = 0.0;
    if (!numberField(json, "latitude", cachedLatitude) || !numberField(json, "longitude", cachedLongitude)
        || std::abs(cachedLatitude - latitude) > 0.05 || std::abs(cachedLongitude - longitude) > 0.05)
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
    double curIsDay = 1.0;
    if (!findJsonNumber(json, "current", "temperature_2m", curTemp))
        return false;
    findJsonNumber(json, "current", "weather_code", curCode);
    findJsonNumber(json, "current", "is_day", curIsDay);

    std::vector<double> highs, lows;
    findJsonArrayNumbers(json, "daily", "temperature_2m_max", highs, 1);
    findJsonArrayNumbers(json, "daily", "temperature_2m_min", lows, 1);

    std::vector<std::string> times;
    std::vector<double> temps, codes, dayFlags;
    findJsonArrayStrings(json, "hourly", "time", times, 48);
    findJsonArrayNumbers(json, "hourly", "temperature_2m", temps, 48);
    findJsonArrayNumbers(json, "hourly", "weather_code", codes, 48);
    findJsonArrayNumbers(json, "hourly", "is_day", dayFlags, 48);

    out.valid = true;
    out.city = city;
    out.currentTempC = curTemp;
    out.currentCode = int(std::round(curCode));
    out.isDay = curIsDay != 0;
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
        entry.isDay = dayFlags.empty() || (i < dayFlags.size() && dayFlags[i] != 0);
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
            entry.isDay = dayFlags.empty() || (i < dayFlags.size() && dayFlags[i] != 0);
            out.hourly.push_back(std::move(entry));
        }
    }
    return true;
}

bool WeatherWidget::parseIpLocation(const std::string &json, Location &out)
{
    if (!jsonTrueField(json, "success"))
        return false;
    if (!stringField(json, "city", out.city) || !stringField(json, "country", out.country)
        || !numberField(json, "latitude", out.latitude) || !numberField(json, "longitude", out.longitude))
        return false;
    stringField(json, "region", out.region);
    findJsonString(json, "timezone", "id", out.timezone);
    if (out.city.empty() || !std::isfinite(out.latitude) || !std::isfinite(out.longitude)
        || out.latitude < -90 || out.latitude > 90
        || out.longitude < -180 || out.longitude > 180)
        return false;
    if (out.timezone.empty())
        out.timezone = "auto";
    return true;
}

std::vector<WeatherWidget::Location> WeatherWidget::parseGeocodingJson(const std::string &json)
{
    std::vector<Location> locations;
    const size_t resultsKey = json.find("\"results\"");
    const size_t arrayStart = resultsKey == std::string::npos ? std::string::npos : json.find('[', resultsKey);
    if (arrayStart == std::string::npos)
        return locations;

    size_t pos = arrayStart + 1;
    while (pos < json.size() && locations.size() < 8) {
        const size_t objectStart = json.find('{', pos);
        if (objectStart == std::string::npos)
            break;
        size_t depth = 0;
        bool inString = false;
        bool escaped = false;
        size_t objectEnd = std::string::npos;
        for (size_t i = objectStart; i < json.size(); ++i) {
            const char ch = json[i];
            if (inString) {
                if (escaped)
                    escaped = false;
                else if (ch == '\\')
                    escaped = true;
                else if (ch == '"')
                    inString = false;
                continue;
            }
            if (ch == '"')
                inString = true;
            else if (ch == '{')
                ++depth;
            else if (ch == '}' && --depth == 0) {
                objectEnd = i;
                break;
            }
        }
        if (objectEnd == std::string::npos)
            break;
        const std::string object = json.substr(objectStart, objectEnd - objectStart + 1);
        Location location;
        if (stringField(object, "name", location.city)) {
            stringField(object, "admin1", location.region);
            stringField(object, "country", location.country);
            stringField(object, "timezone", location.timezone);
            if (numberField(object, "latitude", location.latitude)
                && numberField(object, "longitude", location.longitude)
                && std::isfinite(location.latitude) && std::isfinite(location.longitude)
                && location.latitude >= -90 && location.latitude <= 90
                && location.longitude >= -180 && location.longitude <= 180)
                locations.push_back(std::move(location));
        }
        pos = objectEnd + 1;
    }
    return locations;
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

const char *WeatherWidget::conditionIcon(int code, bool isDay)
{
    if (code == 0)
        return isDay ? "☀" : "☾";
    if (code <= 2)
        return isDay ? "⛅" : "☁";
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
    m_region.clear();
    m_country.clear();
    m_lat = lat;
    m_lon = lon;
    m_timezone = timezone;
    m_manualLocation = true;
    saveLocation();
    m_data = {};
    m_data.city = m_city;
    refreshIfNeeded(true);
}

void WeatherWidget::refreshIfNeeded(bool force)
{
    if (m_fetching && !force)
        return;
    const std::time_t now = std::time(nullptr);
    if (!force && m_data.valid && (now - m_data.fetchedAt) < kCacheMaxAgeSec)
        return;
    startAsyncFetch();
}

void WeatherWidget::detectLocation()
{
    if (m_manualLocation)
        return;
    m_locationJob.cancel();
    m_autoDetecting = true;
    const uint64_t generation = ++m_locationGeneration;
    const auto alive = m_alive;
    m_locationJob = base::runInThread(
        [] { return httpGet("https://ipwho.is/", 4500L); },
        [this, alive, generation](std::string response) {
            if (!*alive || generation != m_locationGeneration)
                return;
            m_autoDetecting = false;
            Location location;
            if (!response.empty() && parseIpLocation(response, location)) {
                const bool changed = std::abs(m_lat - location.latitude) > 0.01
                    || std::abs(m_lon - location.longitude) > 0.01
                    || m_city != location.city || m_country != location.country;
                m_city = location.city;
                m_region = location.region;
                m_country = location.country;
                m_lat = location.latitude;
                m_lon = location.longitude;
                m_timezone = location.timezone;
                m_manualLocation = false;
                saveLocation();
                if (changed) {
                    m_data = {};
                    m_data.city = m_city;
                }
                refreshIfNeeded(changed);
            } else {
                // The saved automatic location is the offline cache; a clean
                // profile stays on Jakarta until an IP lookup succeeds.
                refreshIfNeeded(false);
            }
            requestPaint();
        });
}

void WeatherWidget::useAutomaticLocation()
{
    closeLocationPicker();
    m_manualLocation = false;
    saveLocation();
    detectLocation();
    requestPaint();
}

void WeatherWidget::selectLocation(const Location &location)
{
    m_locationJob.cancel();
    ++m_locationGeneration;
    m_autoDetecting = false;
    m_manualLocation = true;
    m_city = location.city;
    m_region = location.region;
    m_country = location.country;
    m_lat = location.latitude;
    m_lon = location.longitude;
    m_timezone = location.timezone.empty() ? "auto" : location.timezone;
    saveLocation();
    closeLocationPicker();
    m_data = {};
    m_data.city = m_city;
    refreshIfNeeded(true);
    requestPaint();
}

void WeatherWidget::queryChanged(const std::string &query)
{
    m_pendingQuery = trim(query);
    ++m_searchGeneration;
    m_searchJob.cancel();
    m_searchDebounce.stop();
    if (!m_locationPickerContent)
        return;
    m_locationPickerContent->setResults({});
    if (m_pendingQuery.size() < 2) {
        m_locationPickerContent->setStatus(tr("Enter at least two characters"));
        return;
    }
    m_locationPickerContent->setStatus(tr("Searching cities…"));
    m_searchDebounce.start(std::chrono::milliseconds(350));
}

void WeatherWidget::startGeocoding()
{
    if (!m_locationPickerContent || m_pendingQuery.size() < 2)
        return;
    const uint64_t generation = m_searchGeneration;
    const std::string query = m_pendingQuery;
    const auto alive = m_alive;
    m_searchJob.cancel();
    m_searchJob = base::runInThread(
        [query] {
            const std::string url = "https://geocoding-api.open-meteo.com/v1/search?name=" + urlEncode(query)
                + "&count=8&language=en&format=json";
            return httpGet(url, 4500L);
        },
        [this, alive, generation](std::string response) {
            if (!*alive || generation != m_searchGeneration || !m_locationPickerContent)
                return;
            const auto results = parseGeocodingJson(response);
            m_locationPickerContent->setResults(results);
            if (results.empty())
                m_locationPickerContent->setStatus(tr("City not found or service unavailable"));
            requestPaint();
        });
}

void WeatherWidget::resizeLocationPicker()
{
    if (m_locationPicker && m_locationPickerContent) {
        const ui::SizeF size = m_locationPickerContent->sizeHint();
        m_locationPicker->resize(size);
    }
}

void WeatherWidget::closeLocationPicker()
{
    m_searchDebounce.stop();
    ++m_searchGeneration;
    m_searchJob.cancel();
    m_locationPickerContent = nullptr;
    m_locationPicker.reset();
}

void WeatherWidget::openLocationPicker()
{
    if (m_locationPicker || !window())
        return;
    ui::PopupPlacement placement;
    const ui::PointF point = mapToWindow({0, 0});
    placement.anchorRect = {point.x, point.y, 1, 1};
    placement.anchor = ui::PopupAnchor::TopLeft;
    placement.gravity = ui::PopupAnchor::TopLeft;
    placement.flipX = placement.flipY = placement.slide = true;
    m_locationPicker = ui::Window::createPopup(window(), placement, true);
    // Location search is a window, not just a card over the notification
    // centre. Give its full surface the shared theme-aware popover material.
    m_locationPicker->setBackgroundColor(toolkit::CompositorColor::PopoverSurface);
    auto content = std::make_unique<LocationPickerContent>(this);
    m_locationPickerContent = content.get();
    m_locationPicker->setContentView(std::move(content));
    m_locationPicker->onCloseRequested = [this] { closeLocationPicker(); };
    resizeLocationPicker();
    m_locationPicker->show();
    m_locationPickerContent->focusSearch();
}

void WeatherWidget::pointerPress(const ui::PointerEvent &event)
{
    m_locationPressed = event.button == ui::MouseButton::Left
        && event.position.y <= 36 && event.position.x <= 220;
}

void WeatherWidget::pointerRelease(const ui::PointerEvent &event)
{
    const bool open = m_locationPressed && event.button == ui::MouseButton::Left
        && localRect().contains(event.position);
    m_locationPressed = false;
    if (open)
        openLocationPicker();
}

void WeatherWidget::startAsyncFetch()
{
    m_fetchJob.cancel();
    const uint64_t generation = ++m_fetchGeneration;
    m_fetching = true;
    const std::string city = m_city;
    const std::string path = cachePath();
    char url[512];
    std::snprintf(url, sizeof(url),
                  "https://api.open-meteo.com/v1/forecast?"
                  "latitude=%.4f&longitude=%.4f"
                  "&current=temperature_2m,weather_code,is_day"
                  "&hourly=temperature_2m,weather_code,is_day"
                  "&daily=temperature_2m_max,temperature_2m_min"
                  "&temperature_unit=celsius"
                  "&timezone=auto",
                  m_lat, m_lon);
    auto alive = m_alive;
    m_fetchJob = base::runInThread(
            [url = std::string(url)] {
                return httpGet(url, 5000L);
            },
            [this, alive, city, path, generation](std::string response) {
                if (!*alive || generation != m_fetchGeneration)
                    return;
                m_fetching = false;
                WeatherData parsed;
                if (!response.empty() && parseOpenMeteoJson(response, city, parsed)) {
                    parsed.fetchedAt = std::time(nullptr);
                    m_data = parsed;
                    m_offline = false;
                    saveCache(path, response);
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
    const ui::RectF rect = localRect();
    if (rect.width <= 0 || rect.height <= 0)
        return;

    const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
    painter.drawRoundedRect(rect, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
    const ui::Color textColor = tokens.textPrimary;
    const ui::Color mutedColor = tokens.textSecondary;
    const ui::Color divColor = tokens.separator;

    if (!m_data.valid) {
        const std::string title = m_city + (m_manualLocation ? "  ✎" : "  ⌖");
        paintText(painter, {kPadding, kPadding, rect.width - kPadding * 2, 22}, title, textColor, 13.5, 700,
                         ui::Label::TextAlignment::Left);
        const char *msg = m_fetching ? "Memuat cuaca..." : "Offline / Weather unavailable";
        paintText(painter, {kPadding, kPadding + 28, rect.width - kPadding * 2, rect.height - kPadding * 2 - 28},
                         msg, mutedColor, 12.0, 500, ui::Label::TextAlignment::Center);
        return;
    }

    // Top section: City + Condition (left) and large temp (right)
    const std::string curTempStr = std::to_string(int(std::round(m_data.currentTempC))) + "°C";
    const std::string condLine = std::string(conditionIcon(m_data.currentCode, m_data.isDay)) + " "
        + conditionText(m_data.currentCode);
    char hlBuf[64];
    std::snprintf(hlBuf, sizeof(hlBuf), "High: %d°  Low: %d°",
                  int(std::round(m_data.highTempC)), int(std::round(m_data.lowTempC)));

    const std::string title = m_data.city + (m_manualLocation ? "  ✎" : "  ⌖");
    paintText(painter, {kPadding, kPadding, 190, 22}, title, textColor, 14.0, 700, ui::Label::TextAlignment::Left);
    paintText(painter, {kPadding, kPadding + 22, 200, 18}, condLine, mutedColor, 11.5, 500, ui::Label::TextAlignment::Left);
    // The expanded labels fit inside this single-line left column, before the
    // current-temperature block begins at rect.width - kPadding - 120.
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
            paintText(painter, {x, rowY + 15, colW, 18}, conditionIcon(h.weatherCode, h.isDay), textColor, 12.0, 400,
                             ui::Label::TextAlignment::Center);
            paintText(painter, {x, rowY + 34, colW, 16}, tStr, textColor, 11.5, 600, ui::Label::TextAlignment::Center);
        }
    }
}

} // namespace bayu::shell
