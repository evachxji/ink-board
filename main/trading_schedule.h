#pragma once
#include <cstdint>
#include <ctime>

namespace panel {

constexpr int64_t kTradingCalendarIntervalUs = 30LL * 24 * 60 * 60 * 1000000;

struct TradingCalendar {
    bool valid = false;
    int year = 0;
    bool holidays[12][32] = {};

    bool is_holiday(int month, int day) const {
        return valid && month >= 1 && month <= 12 && day >= 1 && day <= 31 &&
               holidays[month - 1][day];
    }
};

bool parse_trading_calendar_json(const char *json, int expected_year, TradingCalendar &calendar);
bool trading_calendar_refresh_due(int64_t last_success_us, int64_t now_us,
                                  const TradingCalendar &calendar, int current_year);
bool is_trading_session(const std::tm &local_now, const TradingCalendar &calendar);

}  // namespace panel
