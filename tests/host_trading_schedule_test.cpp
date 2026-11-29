#include <cassert>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include "trading_schedule.h"

namespace {
std::tm local_time(int year, int month, int day, int weekday, int hour, int minute) {
    std::tm value = {};
    value.tm_year = year - 1900;
    value.tm_mon = month - 1;
    value.tm_mday = day;
    value.tm_wday = weekday;
    value.tm_hour = hour;
    value.tm_min = minute;
    return value;
}
}

int main() {
    assert(panel::kTradingCalendarIntervalUs == 30LL * 24 * 60 * 60 * 1000000);
    panel::TradingCalendar calendar;
    const char *json = R"json({"code":0,"holiday":{
      "01-01":{"holiday":true,"name":"元旦","date":"2026-01-01"},
      "01-04":{"holiday":false,"name":"元旦后补班","date":"2026-01-04"}
    }})json";
    assert(panel::trading_calendar_refresh_due(0, 1, calendar, 2026));
    assert(panel::parse_trading_calendar_json(json, 2026, calendar));
    assert(calendar.valid && calendar.year == 2026);
    assert(calendar.is_holiday(1, 1));
    assert(!calendar.is_holiday(1, 4));  // 补班信息不是节假日，但周末规则仍优先。

    const std::tm new_year = local_time(2026, 1, 1, 4, 10, 0);
    const std::tm adjusted_sunday = local_time(2026, 1, 4, 0, 10, 0);
    const std::tm monday = local_time(2026, 1, 5, 1, 10, 0);
    assert(!panel::is_trading_session(new_year, calendar));
    assert(!panel::is_trading_session(adjusted_sunday, calendar));
    assert(panel::is_trading_session(monday, calendar));

    assert(!panel::is_trading_session(local_time(2026, 1, 5, 1, 9, 29), calendar));
    assert(panel::is_trading_session(local_time(2026, 1, 5, 1, 9, 30), calendar));
    assert(panel::is_trading_session(local_time(2026, 1, 5, 1, 11, 35), calendar));
    assert(!panel::is_trading_session(local_time(2026, 1, 5, 1, 11, 36), calendar));
    assert(!panel::is_trading_session(local_time(2026, 1, 5, 1, 12, 59), calendar));
    assert(panel::is_trading_session(local_time(2026, 1, 5, 1, 13, 0), calendar));
    assert(panel::is_trading_session(local_time(2026, 1, 5, 1, 15, 5), calendar));
    assert(!panel::is_trading_session(local_time(2026, 1, 5, 1, 15, 6), calendar));

    // 年历暂不可用时明确退化为普通周一至周五，周末始终休市。
    panel::TradingCalendar unavailable;
    assert(panel::is_trading_session(monday, unavailable));
    assert(!panel::is_trading_session(adjusted_sunday, unavailable));

    const int64_t success_us = 1000000;
    assert(!panel::trading_calendar_refresh_due(success_us,
        success_us + panel::kTradingCalendarIntervalUs - 1, calendar, 2026));
    assert(panel::trading_calendar_refresh_due(success_us,
        success_us + panel::kTradingCalendarIntervalUs, calendar, 2026));
    assert(panel::trading_calendar_refresh_due(success_us, success_us + 1, calendar, 2027));
    assert(panel::trading_calendar_refresh_due(success_us, success_us + 1, unavailable, 2026));

    assert(!panel::parse_trading_calendar_json("{\"code\":500}", 2026, calendar));
    assert(!panel::parse_trading_calendar_json(json, 2027, calendar));
    assert(calendar.year == 2026);  // 失败不能破坏已有缓存。
    std::puts("trading_schedule tests passed");
    return 0;
}
