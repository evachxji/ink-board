#include "trading_schedule.h"

#include <cstdio>
#include "cJSON.h"
#include "refresh_schedule.h"

namespace panel {

bool parse_trading_calendar_json(const char *json, int expected_year, TradingCalendar &calendar) {
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    const cJSON *holiday = cJSON_GetObjectItemCaseSensitive(root, "holiday");
    if (!cJSON_IsNumber(code) || code->valueint != 0 || !cJSON_IsObject(holiday)) {
        cJSON_Delete(root);
        return false;
    }

    TradingCalendar parsed;
    parsed.year = expected_year;
    int entries = 0;
    for (const cJSON *entry = holiday->child; entry; entry = entry->next) {
        const cJSON *date = cJSON_GetObjectItemCaseSensitive(entry, "date");
        const cJSON *closed = cJSON_GetObjectItemCaseSensitive(entry, "holiday");
        int year = 0, month = 0, day = 0;
        char trailing = 0;
        if (!cJSON_IsString(date) || !cJSON_IsBool(closed) ||
            std::sscanf(date->valuestring, "%d-%d-%d%c", &year, &month, &day, &trailing) != 3 ||
            year != expected_year || month < 1 || month > 12 || day < 1 || day > 31) {
            cJSON_Delete(root);
            return false;
        }
        if (cJSON_IsTrue(closed)) parsed.holidays[month - 1][day] = true;
        ++entries;
    }
    cJSON_Delete(root);
    if (entries == 0) return false;
    parsed.valid = true;
    calendar = parsed;
    return true;
}

bool trading_calendar_refresh_due(int64_t last_success_us, int64_t now_us,
                                  const TradingCalendar &calendar, int current_year) {
    return !calendar.valid || calendar.year != current_year ||
           refresh_due(last_success_us, now_us, kTradingCalendarIntervalUs);
}

bool is_trading_session(const std::tm &local_now, const TradingCalendar &calendar) {
    const int year = local_now.tm_year + 1900;
    if (year < 2024 || local_now.tm_wday == 0 || local_now.tm_wday == 6) return false;
    // 调休上班的周六、周日仍按交易所规则休市；工作日法定节假日由年历排除。
    if (calendar.valid && calendar.year == year &&
        calendar.is_holiday(local_now.tm_mon + 1, local_now.tm_mday)) return false;

    const int minute = local_now.tm_hour * 60 + local_now.tm_min;
    // 收盘后多留 5 分钟，确保任意 5 分钟轮询相位都能补到 11:30 / 15:00 收盘数据。
    return (minute >= 9 * 60 + 30 && minute <= 11 * 60 + 35) ||
           (minute >= 13 * 60 && minute <= 15 * 60 + 5);
}

}  // namespace panel
