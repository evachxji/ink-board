#include "memo.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <ctime>

int main() {
    memo::MemoList memos;
    assert(memos.count() == 0);
    assert(memos.add("", "") == memo::MemoError::kEmptyContent);
    assert(memos.add("开会", "7:30") == memo::MemoError::kInvalidTime);
    assert(memos.add("开会", "24:00") == memo::MemoError::kInvalidTime);
    assert(memos.add("开会", "明天") == memo::MemoError::kInvalidTime);
    assert(memos.add("买牛奶", "") == memo::MemoError::kNone);
    assert(memos.add("开会", "15:00") == memo::MemoError::kNone);
    assert(memos.count() == 2);
    assert(memos.at(0).content == "买牛奶");
    assert(memos.at(1).time == "15:00");

    const std::string json = memos.to_json();
    assert(json.find("\"t\":\"15:00\"") != std::string::npos);
    assert(json.find("\"c\":\"买牛奶\"") != std::string::npos);
    memo::MemoList restored;
    assert(restored.from_json(json));
    assert(restored.count() == 2 && restored.at(1).content == "开会");
    assert(!restored.remove(0) && !restored.remove(3));
    assert(restored.remove(1));
    assert(restored.count() == 1 && restored.at(0).content == "开会");

    restored.clear();
    for (int i = 0; i < memo::kMaxItems; ++i) {
        assert(restored.add("事项" + std::to_string(i + 1), "") == memo::MemoError::kNone);
    }
    assert(restored.count() == memo::kMaxItems);
    assert(restored.add("超出", "") == memo::MemoError::kFull);
    assert(restored.count() == memo::kMaxItems);

    const std::string before_invalid = restored.to_json();
    assert(!restored.from_json("not-json"));
    assert(restored.to_json() == before_invalid);
    restored.clear();
    assert(restored.count() == 0);
    // ---- 闹钟提醒：时间解析 ----
    const std::tm noon_tm = {0, 0, 12, 28, 10, 126, 0, 0, -1};  // 2026-11-28 12:00:00 本地
    const int64_t noon = static_cast<int64_t>(std::mktime(const_cast<std::tm *>(&noon_tm)));
    const auto at = [](int64_t epoch, int &mon, int &day, int &hour, int &min) {
        const std::time_t t = static_cast<std::time_t>(epoch);
        std::tm lt = *std::localtime(&t);
        mon = lt.tm_mon + 1; day = lt.tm_mday; hour = lt.tm_hour; min = lt.tm_min;
    };
    int mon, day, hour, min;
    int64_t r = memo::make_remind_at("", "15:00", noon);  // 今天下午，未过
    at(r, mon, day, hour, min);
    assert(r > noon && mon == 11 && day == 28 && hour == 15 && min == 0);
    r = memo::make_remind_at("", "07:30", noon);  // 今早已过，顺延明天
    at(r, mon, day, hour, min);
    assert(r > noon && mon == 11 && day == 29 && hour == 7 && min == 30);
    r = memo::make_remind_at("2026-12-01", "09:00", noon);  // 显式日期
    at(r, mon, day, hour, min);
    assert(mon == 12 && day == 1 && hour == 9 && min == 0);
    assert(memo::make_remind_at("2026-02-30", "09:00", noon) == -1);  // 非法日期
    assert(memo::make_remind_at("2026-13-01", "09:00", noon) == -1);
    assert(memo::make_remind_at("20261128", "09:00", noon) == -1);
    assert(memo::make_remind_at("", "25:00", noon) == -1);
    assert(memo::make_remind_at("", "", noon) == -1);

    // ---- 到点检查与标记 ----
    memo::MemoList alarms;
    assert(alarms.add("仅展示", "") == memo::MemoError::kNone);
    assert(alarms.next_due_index(noon) == -1);  // 无提醒时间
    assert(alarms.add("未到期", "15:00", noon + 3600) == memo::MemoError::kNone);
    assert(alarms.next_due_index(noon) == -1);  // 还没到
    assert(alarms.add("已到期", "07:30", noon - 60) == memo::MemoError::kNone);
    assert(alarms.next_due_index(noon) == 2);
    alarms.mark_reminded(2);
    assert(alarms.next_due_index(noon) == -1);  // 不重复提醒
    assert(alarms.next_due_index(noon + 7200) == 1);  // 之后轮到第二项

    // ---- JSON 提醒字段往返与旧格式兼容 ----
    const std::string alarm_json = alarms.to_json();
    assert(alarm_json.find("\"r\"") != std::string::npos);
    memo::MemoList alarms_restored;
    assert(alarms_restored.from_json(alarm_json));
    assert(alarms_restored.at(2).reminded && alarms_restored.at(2).remind_at == noon - 60);
    assert(!alarms_restored.at(0).reminded && alarms_restored.at(0).remind_at == 0);
    memo::MemoList legacy;
    assert(legacy.from_json("[{\"t\":\"15:00\",\"c\":\"开会\"}]"));
    assert(legacy.count() == 1 && legacy.at(0).remind_at == 0 && !legacy.at(0).reminded);

    std::puts("memo tests passed");
    return 0;
}
