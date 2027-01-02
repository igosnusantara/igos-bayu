// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/notification/world_clock_widget.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string_view>

#include <curl/curl.h>
#include <unicode/ucal.h>
#include <unicode/ustring.h>

#include "base/i18n.h"
#include "base/json.h"
#include "core/main_loop.h"
#include "shell/common/paint_text.h"
#include "shell/notification/notification_controls.h"
#include "toolkit/compositor_colors.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_field.h"
#include "ui/theme.h"

using bayu::i18n::tr;

namespace bayu::shell {

namespace {

constexpr double kPadding = 12.0;
constexpr double kCardHeight = 132.0;
constexpr double kDialDiameter = 68.0;
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kMaximumResults = 8;

ui::Color cardBg()
{
    return ui::color(toolkit::CompositorColor::NotificationCentreCard);
}

std::string configPath()
{
    std::filesystem::path base;
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        base = xdg;
    else if (const char *home = std::getenv("HOME"); home && *home)
        base = std::filesystem::path(home) / ".config";
    else
        return "/tmp/bayu_world_clock.json";
    return (base / "bayu" / "world-clock.json").string();
}

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return value;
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

size_t appendResponse(char *data, size_t size, size_t count, void *context)
{
    const size_t bytes = size * count;
    static_cast<std::string *>(context)->append(data, bytes);
    return bytes;
}

std::string httpGet(const std::string &url)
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
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 4500L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 4500L);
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

bool timezoneChars(const std::string &timezone, UChar *out, int32_t capacity, int32_t &length)
{
    UErrorCode status = U_ZERO_ERROR;
    u_strFromUTF8(out, capacity, &length, timezone.c_str(), int32_t(timezone.size()), &status);
    return U_SUCCESS(status) && length > 0;
}

bool validTimezone(const std::string &timezone)
{
    UChar id[128];
    int32_t length = 0;
    if (!timezoneChars(timezone, id, int32_t(std::size(id)), length))
        return false;
    UChar canonical[128];
    UBool systemId = false;
    UErrorCode status = U_ZERO_ERROR;
    ucal_getCanonicalTimeZoneID(id, length, canonical, int32_t(std::size(canonical)), &systemId, &status);
    return U_SUCCESS(status) && systemId;
}

struct LocalTime {
    int hour = 0;
    int minute = 0;
    int second = 0;
    int offsetSeconds = 0;
};

LocalTime localTime(std::time_t instant, const std::string &timezone)
{
    UChar id[128];
    int32_t length = 0;
    if (!timezoneChars(timezone, id, int32_t(std::size(id)), length))
        return {};
    UErrorCode status = U_ZERO_ERROR;
    UCalendar *calendar = ucal_open(id, length, "en_US", UCAL_GREGORIAN, &status);
    if (U_FAILURE(status) || !calendar) {
        if (calendar)
            ucal_close(calendar);
        return {};
    }
    ucal_setMillis(calendar, double(instant) * 1000.0, &status);
    LocalTime result;
    if (U_SUCCESS(status)) {
        result.hour = ucal_get(calendar, UCAL_HOUR_OF_DAY, &status);
        result.minute = ucal_get(calendar, UCAL_MINUTE, &status);
        result.second = ucal_get(calendar, UCAL_SECOND, &status);
        const int32_t raw = ucal_get(calendar, UCAL_ZONE_OFFSET, &status);
        const int32_t dst = ucal_get(calendar, UCAL_DST_OFFSET, &status);
        result.offsetSeconds = int((raw + dst) / 1000);
    }
    ucal_close(calendar);
    return result;
}

std::string offsetLabel(int offsetSeconds)
{
    const char sign = offsetSeconds < 0 ? '-' : '+';
    const int minutes = std::abs(offsetSeconds) / 60;
    char text[24];
    if (minutes % 60 == 0)
        std::snprintf(text, sizeof(text), "UTC%c%d", sign, minutes / 60);
    else
        std::snprintf(text, sizeof(text), "UTC%c%02d:%02d", sign, minutes / 60, minutes % 60);
    return text;
}

void drawHand(ui::Painter &painter, double cx, double cy, double angleRad, double length, double width,
              ui::Color color)
{
    const double dx = std::sin(angleRad);
    const double dy = -std::cos(angleRad);
    const double px = -dy * (width * 0.5);
    const double py = dx * (width * 0.5);

    ui::Path path;
    path.moveTo(cx - px, cy - py);
    path.lineTo(cx + dx * length - px * 0.5, cy + dy * length - py * 0.5);
    path.lineTo(cx + dx * length + px * 0.5, cy + dy * length + py * 0.5);
    path.lineTo(cx + px, cy + py);
    path.close();
    painter.fillPath(path, color);
}

std::string cityLabel(const std::string &city, const std::string &region, const std::string &country)
{
    std::string label = city;
    if (!region.empty())
        label += ", " + region;
    if (!country.empty())
        label += (region.empty() ? ", " : ", ") + country;
    return label;
}

} // namespace

const std::array<WorldClockWidget::City, 3> &WorldClockWidget::defaultCities()
{
    static const std::array<City, 3> cities {{
        {"New York", "", "United States", "America/New_York"},
        {"London", "", "United Kingdom", "Europe/London"},
        {"Jakarta", "", "Indonesia", "Asia/Jakarta"},
    }};
    return cities;
}

std::vector<WorldClockWidget::City> WorldClockWidget::offlineMatches(const std::string &query)
{
    static const std::array<City, 48> cities {{
        {"Auckland", "", "New Zealand", "Pacific/Auckland"},
        {"Bandung", "West Java", "Indonesia", "Asia/Jakarta"},
        {"Bangkok", "", "Thailand", "Asia/Bangkok"},
        {"Barcelona", "Catalonia", "Spain", "Europe/Madrid"},
        {"Beijing", "", "China", "Asia/Shanghai"},
        {"Berlin", "", "Germany", "Europe/Berlin"},
        {"Boston", "Massachusetts", "United States", "America/New_York"},
        {"Brisbane", "Queensland", "Australia", "Australia/Brisbane"},
        {"Cairo", "", "Egypt", "Africa/Cairo"},
        {"Cape Town", "", "South Africa", "Africa/Johannesburg"},
        {"Chicago", "Illinois", "United States", "America/Chicago"},
        {"Dubai", "", "United Arab Emirates", "Asia/Dubai"},
        {"Dublin", "", "Ireland", "Europe/Dublin"},
        {"Hanoi", "", "Vietnam", "Asia/Ho_Chi_Minh"},
        {"Hong Kong", "", "China", "Asia/Hong_Kong"},
        {"Honolulu", "Hawaii", "United States", "Pacific/Honolulu"},
        {"Istanbul", "", "Türkiye", "Europe/Istanbul"},
        {"Jakarta", "", "Indonesia", "Asia/Jakarta"},
        {"Johannesburg", "", "South Africa", "Africa/Johannesburg"},
        {"Karachi", "", "Pakistan", "Asia/Karachi"},
        {"Kolkata", "West Bengal", "India", "Asia/Kolkata"},
        {"Kuala Lumpur", "", "Malaysia", "Asia/Kuala_Lumpur"},
        {"Lagos", "", "Nigeria", "Africa/Lagos"},
        {"Lima", "", "Peru", "America/Lima"},
        {"Lisbon", "", "Portugal", "Europe/Lisbon"},
        {"Los Angeles", "California", "United States", "America/Los_Angeles"},
        {"Madrid", "", "Spain", "Europe/Madrid"},
        {"Manila", "", "Philippines", "Asia/Manila"},
        {"Melbourne", "Victoria", "Australia", "Australia/Melbourne"},
        {"Mexico City", "", "Mexico", "America/Mexico_City"},
        {"Moscow", "", "Russia", "Europe/Moscow"},
        {"Mumbai", "Maharashtra", "India", "Asia/Kolkata"},
        {"Nairobi", "", "Kenya", "Africa/Nairobi"},
        {"New Delhi", "Delhi", "India", "Asia/Kolkata"},
        {"New York", "New York", "United States", "America/New_York"},
        {"Paris", "", "France", "Europe/Paris"},
        {"Rio de Janeiro", "", "Brazil", "America/Sao_Paulo"},
        {"Riyadh", "", "Saudi Arabia", "Asia/Riyadh"},
        {"San Francisco", "California", "United States", "America/Los_Angeles"},
        {"Santiago", "", "Chile", "America/Santiago"},
        {"Seoul", "", "South Korea", "Asia/Seoul"},
        {"Shanghai", "", "China", "Asia/Shanghai"},
        {"Singapore", "", "Singapore", "Asia/Singapore"},
        {"Sydney", "New South Wales", "Australia", "Australia/Sydney"},
        {"Tokyo", "", "Japan", "Asia/Tokyo"},
        {"Toronto", "Ontario", "Canada", "America/Toronto"},
        {"Vancouver", "British Columbia", "Canada", "America/Vancouver"},
        {"Zurich", "", "Switzerland", "Europe/Zurich"},
    }};
    const std::string needle = lower(trim(query));
    std::vector<City> matches;
    if (needle.empty())
        return matches;
    for (const City &city : cities) {
        const std::string haystack = lower(city.name + " " + city.region + " " + city.country + " " + city.timezone);
        if (haystack.find(needle) != std::string::npos) {
            matches.push_back(city);
            if (matches.size() == kMaximumResults)
                break;
        }
    }
    return matches;
}

std::vector<WorldClockWidget::City> WorldClockWidget::parseGeocodingJson(const std::string &text)
{
    std::vector<City> cities;
    const std::optional<base::json::Value> root = base::json::Value::parse(text);
    if (!root || !(*root)["results"].isArray())
        return cities;
    for (const base::json::Value &entry : (*root)["results"].toArray()) {
        City city;
        city.name = entry["name"].toString();
        city.region = entry["admin1"].toString();
        city.country = entry["country"].toString();
        city.timezone = entry["timezone"].toString();
        if (!city.name.empty() && validTimezone(city.timezone)) {
            cities.push_back(std::move(city));
            if (cities.size() == kMaximumResults)
                break;
        }
    }
    return cities;
}

class WorldClockWidget::CityPickerContent final : public ui::View
{
public:
    explicit CityPickerContent(WorldClockWidget *owner)
        : m_owner(owner)
    {
        m_title = addChild<ui::Label>(tr("Choose a city"));
        m_title->setWeight(650);
        m_field = addChild<ui::TextField>();
        m_field->setPlaceholder(tr("Search city or country"));
        m_field->setSelectByMouse(true);
        m_field->onTextChanged = [this] { m_owner->queryChanged(m_field->text()); };
        m_status = addChild<ui::Label>(tr("Search cities worldwide"));
        m_status->setElide(ui::Label::Elide::Right);

        for (size_t i = 0; i < kMaximumResults; ++i) {
            PillButton *button = addChild<PillButton>(std::string());
            button->setVisible(false);
            button->onClicked = [this, i] {
                if (i < m_results.size())
                    m_owner->selectCity(m_results[i]);
            };
            m_buttons.push_back(button);
        }
        m_reset = addChild<PillButton>(tr("Reset to Default"));
        m_reset->onClicked = [this] { m_owner->resetCities(); };
    }

    void focusSearch() { m_field->setFocus(); }

    bool hasResults() const { return !m_results.empty(); }

    void setStatus(std::string status)
    {
        m_status->setText(std::move(status));
        m_status->setVisible(true);
        requestLayout();
    }

    void setResults(std::vector<City> results)
    {
        m_results = std::move(results);
        const std::time_t now = std::time(nullptr);
        for (size_t i = 0; i < m_buttons.size(); ++i) {
            const bool visible = i < m_results.size();
            m_buttons[i]->setVisible(visible);
            if (!visible)
                continue;
            const City &city = m_results[i];
            const std::string label = cityLabel(city.name, city.region, city.country) + " (" + city.timezone + " · "
                    + offsetLabel(localTime(now, city.timezone).offsetSeconds) + ")";
            m_buttons[i]->setText(label);
        }
        requestLayout();
        m_owner->resizeCityPicker();
    }

    ui::SizeF sizeHint() const override
    {
        return {380, 142 + 32 * double(m_results.size())};
    }

protected:
    void layout() override
    {
        constexpr double inset = 12;
        const double width = std::max(0.0, geometry().width - inset * 2);
        m_title->setGeometry({inset, 10, width, 22});
        m_field->setGeometry({inset, 38, width, 32});
        m_status->setGeometry({inset, 76, width, 18});
        for (size_t i = 0; i < m_buttons.size(); ++i)
            m_buttons[i]->setGeometry({inset, 98 + 32 * double(i), width, 28});
        m_reset->setGeometry({inset, 104 + 32 * double(m_results.size()), width, 28});
    }

    void paint(ui::Painter &painter) override
    {
        const auto tokens = toolkit::BayuSurfaceTokens::current();
        painter.drawRoundedRect(localRect(), {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
    }

private:
    WorldClockWidget *m_owner;
    ui::Label *m_title = nullptr;
    ui::TextField *m_field = nullptr;
    ui::Label *m_status = nullptr;
    std::vector<PillButton *> m_buttons;
    PillButton *m_reset = nullptr;
    std::vector<City> m_results;
};

WorldClockWidget::WorldClockWidget()
    : m_cities(defaultCities())
    , m_timer(core::mainLoop())
    , m_searchDebounce(core::mainLoop())
{
    loadCities();
    m_timer.setInterval(std::chrono::seconds(1));
    m_timer.onTimeout = [this] { requestPaint(); };
    m_searchDebounce.setSingleShot(true);
    m_searchDebounce.setInterval(std::chrono::milliseconds(350));
    m_searchDebounce.onTimeout = [this] { startGeocoding(); };
}

WorldClockWidget::~WorldClockWidget()
{
    *m_alive = false;
    m_timer.stop();
    m_searchDebounce.stop();
    m_searchJob.cancel();
    m_cityPicker.reset();
}

void WorldClockWidget::loadCities()
{
    std::ifstream file(configPath());
    if (!file)
        return;
    const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const std::optional<base::json::Value> root = base::json::Value::parse(json);
    const base::json::Value &stored = root ? (*root)["world_clock_cities"] : base::json::Value();
    if (!stored.isArray() || stored.size() != m_cities.size())
        return;
    std::array<City, 3> loaded;
    for (size_t i = 0; i < loaded.size(); ++i) {
        const base::json::Value &entry = stored[i];
        loaded[i] = {entry["name"].toString(), entry["region"].toString(), entry["country"].toString(),
                     entry["timezone"].toString()};
        if (loaded[i].name.empty() || !validTimezone(loaded[i].timezone))
            return;
    }
    m_cities = std::move(loaded);
}

void WorldClockWidget::saveCities() const
{
    base::json::Value root = base::json::Value::object();
    base::json::Value cities(base::json::Value::Array {});
    for (const City &city : m_cities) {
        base::json::Value entry = base::json::Value::object();
        entry.insert("name", city.name);
        entry.insert("region", city.region);
        entry.insert("country", city.country);
        entry.insert("timezone", city.timezone);
        cities.append(std::move(entry));
    }
    root.insert("world_clock_cities", std::move(cities));
    const std::string path = configPath();
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    std::ofstream file(path, std::ios::trunc);
    if (file)
        file << root.serialize(false) << '\n';
}

void WorldClockWidget::setActive(bool active)
{
    if (active) {
        requestPaint();
        if (!m_timer.isActive())
            m_timer.start();
    } else {
        m_timer.stop();
    }
}

double WorldClockWidget::heightForWidth(double) const
{
    return kCardHeight;
}

ui::SizeF WorldClockWidget::sizeHint() const
{
    return {356.0, kCardHeight};
}

void WorldClockWidget::paint(ui::Painter &painter)
{
    const ui::RectF rect = localRect();
    if (rect.width <= 0 || rect.height <= 0)
        return;

    const std::time_t now = std::time(nullptr);
    const double colW = (rect.width - kPadding * 2) / double(m_cities.size());
    const toolkit::BayuSurfaceTokens tokens = toolkit::BayuSurfaceTokens::current();
    painter.drawRoundedRect(rect, {tokens.innerRadius, 0, ui::themeCorners()}, cardBg());
    const ui::Color textColor = tokens.textPrimary;
    const ui::Color mutedColor = tokens.textSecondary;

    for (size_t i = 0; i < m_cities.size(); ++i) {
        const City &city = m_cities[i];
        const LocalTime local = localTime(now, city.timezone);
        const bool isDay = (local.hour >= 6 && local.hour < 18);

        const double cellX = kPadding + double(i) * colW;
        const double dialX = cellX + (colW - kDialDiameter) * 0.5;
        const double dialY = kPadding;
        const double cx = dialX + kDialDiameter * 0.5;
        const double cy = dialY + kDialDiameter * 0.5;
        const double radius = kDialDiameter * 0.5;

        const ui::Color dialBg = isDay ? ui::Color {248, 249, 252, 245} : ui::Color {28, 30, 38, 245};
        const ui::Color tickColor = isDay ? ui::Color {30, 35, 45, 160} : ui::Color {230, 235, 245, 160};
        const ui::Color handColor = isDay ? ui::Color {24, 28, 36, 255} : ui::Color {242, 244, 248, 255};
        const ui::Color secColor = tokens.accent;

        painter.drawRoundedRect({dialX, dialY, kDialDiameter, kDialDiameter},
                                {radius, 0, ui::Corners::Circular}, dialBg);

        for (int hour = 0; hour < 12; ++hour) {
            const double angle = hour * (kPi / 6.0);
            const bool major = (hour % 3 == 0);
            const double inner = radius - (major ? 7.0 : 4.5);
            const double outer = radius - 2.5;
            ui::Path tick;
            tick.moveTo(cx + std::sin(angle) * inner, cy - std::cos(angle) * inner);
            tick.lineTo(cx + std::sin(angle) * outer, cy - std::cos(angle) * outer);
            painter.strokePath(tick, tickColor, major ? 1.6 : 1.0);
        }

        const double secAngle = (local.second / 60.0) * 2.0 * kPi;
        const double minAngle = ((local.minute + local.second / 60.0) / 60.0) * 2.0 * kPi;
        const double hourAngle = (((local.hour % 12) + local.minute / 60.0) / 12.0) * 2.0 * kPi;
        drawHand(painter, cx, cy, hourAngle, radius * 0.48, 2.8, handColor);
        drawHand(painter, cx, cy, minAngle, radius * 0.68, 2.0, handColor);
        drawHand(painter, cx, cy, secAngle, radius * 0.76, 1.1, secColor);
        painter.drawRoundedRect({cx - 2.5, cy - 2.5, 5.0, 5.0}, {2.5, 0, ui::Corners::Circular}, secColor);

        paintText(painter, {cellX, dialY + kDialDiameter + 6.0, colW, 16.0}, city.name, textColor, 11.5, 600,
                  ui::Label::TextAlignment::Center);
        char timeBuf[16];
        std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", local.hour, local.minute);
        paintText(painter, {cellX, dialY + kDialDiameter + 22.0, colW, 14.0}, timeBuf, mutedColor, 10.5, 500,
                  ui::Label::TextAlignment::Center);
        paintText(painter, {cellX, dialY + kDialDiameter + 36.0, colW, 12.0}, tr("Click to change"),
                  tokens.accent, 8.5, 500, ui::Label::TextAlignment::Center);
    }
}

void WorldClockWidget::pointerPress(const ui::PointerEvent &event)
{
    m_pressedSlot = -1;
    if (event.button != ui::MouseButton::Left || !localRect().contains(event.position))
        return;
    const double colW = (geometry().width - kPadding * 2) / double(m_cities.size());
    const int slot = int((event.position.x - kPadding) / colW);
    if (slot >= 0 && slot < int(m_cities.size()))
        m_pressedSlot = slot;
}

void WorldClockWidget::pointerRelease(const ui::PointerEvent &event)
{
    const int slot = m_pressedSlot;
    m_pressedSlot = -1;
    if (event.button != ui::MouseButton::Left || slot < 0 || !localRect().contains(event.position))
        return;
    const double colW = (geometry().width - kPadding * 2) / double(m_cities.size());
    const int releasedSlot = int((event.position.x - kPadding) / colW);
    if (releasedSlot == slot)
        openCityPicker(size_t(slot));
}

void WorldClockWidget::openCityPicker(size_t slot)
{
    if (m_cityPicker) {
        closeCityPicker();
        return;
    }
    if (!window() || slot >= m_cities.size())
        return;
    m_targetSlot = slot;
    const double colW = (geometry().width - kPadding * 2) / double(m_cities.size());
    const ui::PointF anchor = mapToWindow({kPadding + colW * (double(slot) + 0.5), kCardHeight});
    ui::PopupPlacement placement;
    placement.anchorRect = {anchor.x, anchor.y, 1, 1};
    placement.anchor = ui::PopupAnchor::TopLeft;
    placement.gravity = ui::PopupAnchor::TopLeft;
    placement.flipX = placement.flipY = placement.slide = true;
    m_cityPicker = ui::Window::createPopup(window(), placement, true);
    // Keep city selection consistent with the active Bayu surface tokens.
    m_cityPicker->setBackgroundColor(toolkit::CompositorColor::PopoverSurface);
    auto content = std::make_unique<CityPickerContent>(this);
    m_cityPickerContent = content.get();
    m_cityPicker->setContentView(std::move(content));
    m_cityPicker->onCloseRequested = [this] { closeCityPicker(); };
    m_cityPicker->addShortcut(0, ui::key::Escape, [this] { closeCityPicker(); });
    resizeCityPicker();
    m_cityPicker->show();
    m_cityPickerContent->focusSearch();
}

void WorldClockWidget::closeCityPicker()
{
    m_searchDebounce.stop();
    ++m_searchGeneration;
    m_searchJob.cancel();
    m_cityPickerContent = nullptr;
    m_cityPicker.reset();
}

void WorldClockWidget::queryChanged(const std::string &query)
{
    m_pendingQuery = trim(query);
    ++m_searchGeneration;
    m_searchJob.cancel();
    m_searchDebounce.stop();
    if (!m_cityPickerContent)
        return;
    if (m_pendingQuery.size() < 2) {
        m_cityPickerContent->setResults({});
        m_cityPickerContent->setStatus(tr("Enter at least two characters"));
        return;
    }
    m_cityPickerContent->setResults(offlineMatches(m_pendingQuery));
    m_cityPickerContent->setStatus(tr("Searching online; offline matches are shown"));
    m_searchDebounce.start(std::chrono::milliseconds(350));
}

void WorldClockWidget::startGeocoding()
{
    if (!m_cityPickerContent || m_pendingQuery.size() < 2)
        return;
    const uint64_t generation = m_searchGeneration;
    const std::string query = m_pendingQuery;
    const auto alive = m_alive;
    m_searchJob.cancel();
    m_searchJob = base::runInThread(
        [query] {
            const std::string url = "https://geocoding-api.open-meteo.com/v1/search?name=" + urlEncode(query)
                    + "&count=8&language=en&format=json";
            return httpGet(url);
        },
        [this, alive, generation](std::string response) {
            if (!*alive || generation != m_searchGeneration || !m_cityPickerContent)
                return;
            const std::vector<City> results = parseGeocodingJson(response);
            if (!results.empty()) {
                m_cityPickerContent->setResults(results);
                m_cityPickerContent->setStatus(tr("Choose a city"));
            } else if (m_cityPickerContent->hasResults()) {
                m_cityPickerContent->setStatus(tr("Showing offline city matches"));
            } else {
                m_cityPickerContent->setStatus(tr("No city found or service unavailable"));
            }
        });
}

void WorldClockWidget::resizeCityPicker()
{
    if (m_cityPicker && m_cityPickerContent)
        m_cityPicker->resize(m_cityPickerContent->sizeHint());
}

void WorldClockWidget::selectCity(const City &city)
{
    if (m_targetSlot >= m_cities.size() || !validTimezone(city.timezone))
        return;
    m_cities[m_targetSlot] = city;
    saveCities();
    closeCityPicker();
    requestPaint();
}

void WorldClockWidget::resetCities()
{
    m_cities = defaultCities();
    saveCities();
    closeCityPicker();
    requestPaint();
}

} // namespace bayu::shell
