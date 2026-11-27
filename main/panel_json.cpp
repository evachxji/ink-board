#include "panel_json.h"

#include <cmath>
#include <cstring>
#include <limits>
#include "cJSON.h"
#include "panel_utils.h"

namespace panel {
namespace {

bool number(cJSON *object, const char *key, double &value) {
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(item) || !std::isfinite(item->valuedouble)) return false;
    value = item->valuedouble;
    return true;
}

bool integer(cJSON *object, const char *key, int &target, int minimum, int maximum) {
    double value;
    if (!number(object, key, value)) return false;
    if (value < minimum) value = minimum;
    if (value > maximum) value = maximum;
    target = static_cast<int>(value);
    return true;
}

bool unsigned_integer(cJSON *object, const char *key, uint32_t &target) {
    double value;
    if (!number(object, key, value)) return false;
    if (value < 0) value = 0;
    const double maximum = static_cast<double>(std::numeric_limits<uint32_t>::max());
    if (value > maximum) value = maximum;
    target = static_cast<uint32_t>(value);
    return true;
}

bool real(cJSON *object, const char *key, double &target) {
    double value;
    if (!number(object, key, value)) return false;
    target = value;
    return true;
}

bool string(cJSON *object, const char *key, char *target, std::size_t size) {
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsString(item) || !item->valuestring) return false;
    if (std::strlen(item->valuestring) >= size) return false;
    std::memcpy(target, item->valuestring, std::strlen(item->valuestring) + 1);
    return true;
}

bool parse_quota(cJSON *object, Quota &quota) {
    if (!cJSON_IsObject(object)) return false;
    bool changed = integer(object, "percent", quota.percent, 0, 100);
    changed = unsigned_integer(object, "reset_seconds", quota.reset_seconds) || changed;
    if (changed) quota.valid = true;
    return changed;
}

}  // namespace

bool parse_panel_json(const char *json, PanelData &data) {
    if (!json) return false;
    cJSON *root = cJSON_ParseWithOpts(json, nullptr, true);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return false;
    }
    PanelData updated = data;
    bool changed = false;

    cJSON *weather = cJSON_GetObjectItemCaseSensitive(root, "weather");
    if (cJSON_IsObject(weather)) {
        changed = integer(weather, "temperature", updated.temperature, -99, 99) || changed;
    }
    cJSON *gold = cJSON_GetObjectItemCaseSensitive(root, "gold");
    if (cJSON_IsObject(gold)) {
        if (real(gold, "price", updated.gold_price)) {
            updated.gold_valid = true;
            changed = true;
        }
    }
    cJSON *market = cJSON_GetObjectItemCaseSensitive(root, "market");
    if (cJSON_IsObject(market)) {
        cJSON *indices = cJSON_GetObjectItemCaseSensitive(market, "indices");
        if (cJSON_IsArray(indices)) {
            for (int i = 0; i < 3; ++i) {
                cJSON *quote = cJSON_GetArrayItem(indices, i);
                if (!cJSON_IsObject(quote)) continue;
                changed = string(quote, "name", updated.indices[i].name,
                                 sizeof(updated.indices[i].name)) || changed;
                const bool value_changed = real(quote, "value", updated.indices[i].value);
                const bool percent_changed = real(quote, "change_percent", updated.indices[i].change_percent);
                if (value_changed || percent_changed) {
                    updated.indices_valid[i] = true;
                    changed = true;
                }
            }
        }
        const bool up_changed = integer(market, "up", updated.stocks_up, 0, 1000000);
        const bool down_changed = integer(market, "down", updated.stocks_down, 0, 1000000);
        if (up_changed || down_changed) {
            updated.breadth_valid = true;
            changed = true;
        }
    }
    cJSON *kimi = cJSON_GetObjectItemCaseSensitive(root, "kimi");
    if (cJSON_IsArray(kimi)) {
        for (int i = 0; i < 2; ++i) {
            cJSON *account = cJSON_GetArrayItem(kimi, i);
            if (!cJSON_IsObject(account)) continue;
            changed = parse_quota(cJSON_GetObjectItemCaseSensitive(account, "interval"),
                                  updated.kimi[i].interval) || changed;
            changed = parse_quota(cJSON_GetObjectItemCaseSensitive(account, "weekly"),
                                  updated.kimi[i].weekly) || changed;
        }
    }
    cJSON_Delete(root);
    if (changed) data = updated;
    return changed;
}

}  // namespace panel
