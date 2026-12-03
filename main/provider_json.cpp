#include "provider_json.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "cJSON.h"

namespace panel {
namespace {

cJSON *object(cJSON *parent, const char *key) {
    return cJSON_GetObjectItemCaseSensitive(parent, key);
}

bool number(cJSON *parent, const char *key, double &value) {
    cJSON *item = object(parent, key);
    if (cJSON_IsNumber(item)) {
        value = item->valuedouble;
        return true;
    }
    if (cJSON_IsString(item) && item->valuestring) {
        // cJSON handles JSON numbers; this small parser handles Kimi's integer/decimal
        // strings without pulling newlib's full strtod/gdtoa code into the 1 MiB app.
        const char *cursor = item->valuestring;
        bool negative = false;
        if (*cursor == '+' || *cursor == '-') {
            negative = *cursor == '-';
            ++cursor;
        }
        if (*cursor < '0' || *cursor > '9') return false;
        value = 0;
        while (*cursor >= '0' && *cursor <= '9') value = value * 10 + (*cursor++ - '0');
        if (*cursor == '.') {
            ++cursor;
            double place = 0.1;
            while (*cursor >= '0' && *cursor <= '9') {
                value += (*cursor++ - '0') * place;
                place *= 0.1;
            }
        }
        if (*cursor != '\0') return false;
        if (negative) value = -value;
        return true;
    }
    return false;
}

const char *text(cJSON *parent, const char *key) {
    cJSON *item = object(parent, key);
    return cJSON_IsString(item) ? item->valuestring : nullptr;
}

int days_before_year(int year) {
    --year;
    return 365 * year + year / 4 - year / 100 + year / 400;
}

bool parse_reset_time(const char *value, std::time_t &result) {
    if (!value || std::strlen(value) < 19) return false;
    int year, month, day, hour, minute, second;
    if (std::sscanf(value, "%4d-%2d-%2dT%2d:%2d:%2d",
                    &year, &month, &day, &hour, &minute, &second) != 6)
        return false;
    if (year < 1970 || month < 1 || month > 12 || day < 1 || day > 31 ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60)
        return false;
    static const int month_days[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    int days = days_before_year(year) - days_before_year(1970) + month_days[month - 1] + day - 1;
    if (month > 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) ++days;
    std::int64_t epoch = static_cast<std::int64_t>(days) * 86400 + hour * 3600 + minute * 60 + second;
    const char *zone = std::strchr(value + 19, 'Z');
    const char *sign = value[19] == '+' || value[19] == '-' ? value + 19 : nullptr;
    if (!zone && !sign && std::strlen(value) > 19) return false;
    if (sign) {
        int zone_hour, zone_minute;
        if (std::sscanf(sign + 1, "%2d:%2d", &zone_hour, &zone_minute) != 2 ||
            zone_hour > 23 || zone_minute > 59) return false;
        const int offset = (zone_hour * 60 + zone_minute) * 60;
        epoch += *sign == '+' ? -offset : offset;
    }
    result = static_cast<std::time_t>(epoch);
    return true;
}

bool parse_quota(cJSON *detail, cJSON *window, bool default_weekly,
                 std::time_t now, Quota &quota, bool &weekly) {
    if (!cJSON_IsObject(detail)) return false;
    double used = 0, limit;
    // Unused sliding-window quotas omit "used" instead of sending zero.
    if (object(detail, "used") && !number(detail, "used", used)) return false;
    if (!number(detail, "limit", limit) || limit <= 0) return false;
    Quota updated = quota;
    updated.valid = true;
    const double rounded = used * 100.0 / limit;
    const int used_percent = static_cast<int>(rounded >= 0 ? rounded + 0.5 : rounded - 0.5);
    updated.percent = used_percent < 0 ? 100 : (used_percent > 100 ? 0 : 100 - used_percent);
    std::time_t reset_at;
    if (parse_reset_time(text(detail, "resetTime"), reset_at)) {
        const std::int64_t seconds = static_cast<std::int64_t>(reset_at) - static_cast<std::int64_t>(now);
        updated.reset_seconds = seconds <= 0 ? 0 :
            (seconds > 0xffffffffLL ? 0xffffffffUL : static_cast<std::uint32_t>(seconds));
    }
    weekly = default_weekly;
    const char *unit = text(window, "timeUnit");
    if (unit) weekly = std::strcmp(unit, "TIME_UNIT_WEEK") == 0;
    quota = updated;
    return true;
}

}  // namespace

bool parse_ip_location_json(const char *json, double &latitude, double &longitude) {
    cJSON *root = cJSON_ParseWithOpts(json, nullptr, true);
    double lat, lon;
    cJSON *success = object(root, "success");
    const bool ok = (!success || cJSON_IsTrue(success)) &&
                    number(root, "latitude", lat) && number(root, "longitude", lon) &&
                    lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180;
    if (ok) {
        latitude = lat;
        longitude = lon;
    }
    cJSON_Delete(root);
    return ok;
}

int weather_icon_index(int code) {
    switch (code) {
        case 0: case 1: return 0;
        case 2: return 1;
        case 3: return 2;
        case 45: case 48: return 10;
        case 51: case 53: case 55: return 3;
        case 56: case 57: case 66: case 67: return 7;
        case 61: case 63: case 80: case 81: return 4;
        case 65: case 82: return 5;
        case 71: case 73: case 77: case 85: return 8;
        case 75: case 86: return 9;
        case 95: case 96: case 99: return 6;
        default: return 1;
    }
}

bool parse_weather_api_json(const char *json, PanelData &data) {
    cJSON *root = cJSON_ParseWithOpts(json, nullptr, true);
    cJSON *current = object(root, "current");
    double code;
    const bool ok = number(current, "weather_code", code) && code >= 0 && code <= 99;
    if (ok) {
        data.weather_code = static_cast<int>(code);
        data.weather_valid = true;
    }
    cJSON_Delete(root);
    return ok;
}

bool parse_market_api_json(const char *json, PanelData &data) {
    PanelData updated = data;
    bool changed = false;
    const char *symbols[] = {"hq_str_s_sh000001", "hq_str_s_sh000300", "hq_str_s_sz399006"};
    for (int index = 0; index < 3; ++index) {
        const char *quote = std::strstr(json, symbols[index]);
        const char *name = quote ? std::strchr(quote, '"') : nullptr;
        const char *values = name ? std::strchr(name, ',') : nullptr;
        double price, change_amount, change_percent;
        if (values && std::sscanf(values + 1, "%lf,%lf,%lf",
                                  &price, &change_amount, &change_percent) == 3) {
            updated.indices[index].value = price;
            updated.indices[index].change_percent = change_percent;
            updated.indices_valid[index] = true;
            changed = true;
        }
    }

    const char *gold = std::strstr(json, "hq_str_gds_AU9999");
    const char *values = gold ? std::strchr(gold, '"') : nullptr;
    if (values) {
        ++values;
        double price, previous_close;
        const char *previous = values;
        for (int field = 0; field < 7 && previous; ++field)
            previous = std::strchr(previous + 1, ',');
        if (std::sscanf(values, "%lf", &price) == 1 && previous &&
            std::sscanf(previous + 1, "%lf", &previous_close) == 1) {
            updated.gold_price = price;
            updated.gold_change = price - previous_close;
            updated.gold_valid = true;
            changed = true;
        }
    }
    if (changed) data = updated;
    return changed;
}

bool parse_breadth_api_json(const char *json, PanelData &data) {
    cJSON *root = cJSON_ParseWithOpts(json, nullptr, true);
    cJSON *distribution = object(object(root, "data"), "fenbu");
    if (!cJSON_IsArray(distribution)) {
        cJSON_Delete(root);
        return false;
    }
    int up = 0, down = 0;
    cJSON *bucket = nullptr;
    cJSON_ArrayForEach(bucket, distribution) {
        if (!cJSON_IsObject(bucket)) continue;
        cJSON *count = bucket->child;
        if (!count || !count->string || !cJSON_IsNumber(count)) continue;
        const int band = std::atoi(count->string);
        if (band > 0) up += count->valueint;
        else if (band < 0) down += count->valueint;
    }
    cJSON_Delete(root);
    data.stocks_up = up;
    data.stocks_down = down;
    data.breadth_valid = true;
    return true;
}

bool parse_kimi_api_json(const char *json, std::time_t now, int account, PanelData &data) {
    if (account < 0 || account > 1) return false;
    cJSON *root = cJSON_ParseWithOpts(json, nullptr, true);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }
    PanelData updated = data;
    bool changed = false, weekly = false;
    if (parse_quota(object(root, "usage"), nullptr, true, now,
                    updated.kimi[account].weekly, weekly))
        changed = true;
    cJSON *limits = object(root, "limits");
    cJSON *item = nullptr;
    cJSON_ArrayForEach(item, limits) {
        Quota parsed = updated.kimi[account].interval;
        if (parse_quota(object(item, "detail"), object(item, "window"), false, now,
                        parsed, weekly)) {
            if (weekly) updated.kimi[account].weekly = parsed;
            else updated.kimi[account].interval = parsed;
            changed = true;
        }
    }
    cJSON_Delete(root);
    if (changed) data = updated;
    return changed;
}

}  // namespace panel
