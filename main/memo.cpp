#include "memo.h"

#include <cJSON.h>

#include <ctime>

namespace memo {
namespace {
const Item kEmptyItem = {};
}

bool valid_time_label(const std::string &time) {
    if (time.empty()) return true;
    if (time.size() != 5 || time[2] != ':') return false;
    for (int i : {0, 1, 3, 4})
        if (time[i] < '0' || time[i] > '9') return false;
    const int hour = (time[0] - '0') * 10 + time[1] - '0';
    const int minute = (time[3] - '0') * 10 + time[4] - '0';
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

const Item &MemoList::at(int index) const {
    return index >= 0 && index < count() ? items_[index] : kEmptyItem;
}

MemoError MemoList::add(const std::string &content, const std::string &time, int64_t remind_at) {
    if (content.empty()) return MemoError::kEmptyContent;
    if (!valid_time_label(time)) return MemoError::kInvalidTime;
    if (count() >= kMaxItems) return MemoError::kFull;
    Item item{time, content};
    item.remind_at = remind_at;
    items_.push_back(std::move(item));
    return MemoError::kNone;
}

int MemoList::next_due_index(int64_t now) const {
    for (int i = 0; i < count(); ++i) {
        if (items_[i].remind_at > 0 && !items_[i].reminded && now >= items_[i].remind_at) return i;
    }
    return -1;
}

void MemoList::mark_reminded(int index) {
    if (index >= 0 && index < count()) items_[index].reminded = true;
}

int64_t make_remind_at(const std::string &date, const std::string &time, int64_t now) {
    if (time.empty() || !valid_time_label(time)) return -1;
    const int hour = (time[0] - '0') * 10 + time[1] - '0';
    const int minute = (time[3] - '0') * 10 + time[4] - '0';
    std::tm tm = {};
    if (date.empty()) {
        const std::time_t now_t = static_cast<std::time_t>(now);
        std::tm today = *std::localtime(&now_t);
        tm = today;
    } else {
        if (date.size() != 10 || date[4] != '-' || date[7] != '-') return -1;
        for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
            if (date[i] < '0' || date[i] > '9') return -1;
        const int year = std::stoi(date.substr(0, 4));
        const int month = std::stoi(date.substr(5, 2));
        const int day = std::stoi(date.substr(8, 2));
        if (month < 1 || month > 12 || day < 1 || day > 31) return -1;
        tm.tm_year = year - 1900;
        tm.tm_mon = month - 1;
        tm.tm_mday = day;
    }
    tm.tm_hour = hour;
    tm.tm_min = minute;
    tm.tm_sec = 0;
    tm.tm_isdst = -1;
    // mktime 会把归一化结果写回 tm，先留原始年月日用于非法日期校验。
    const int orig_year = tm.tm_year;
    const int orig_mon = tm.tm_mon;
    const int orig_mday = tm.tm_mday;
    const int64_t result = static_cast<int64_t>(std::mktime(&tm));
    if (result < 0) return -1;
    if (!date.empty()) {
        // mktime 会归一化 2 月 30 日之类的非法日期，回读校验。
        const std::time_t result_t = static_cast<std::time_t>(result);
        std::tm check = *std::localtime(&result_t);
        if (check.tm_year != orig_year || check.tm_mon != orig_mon || check.tm_mday != orig_mday) return -1;
        return result;
    }
    if (result <= now) {
        tm.tm_mday += 1;  // 今天的该时刻已过，顺延到明天
        return static_cast<int64_t>(std::mktime(&tm));
    }
    return result;
}

bool MemoList::remove(int one_based_index) {
    if (one_based_index < 1 || one_based_index > count()) return false;
    items_.erase(items_.begin() + one_based_index - 1);
    return true;
}

std::string MemoList::to_json() const {
    cJSON *array = cJSON_CreateArray();
    for (const auto &entry : items_) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "t", entry.time.c_str());
        cJSON_AddStringToObject(item, "c", entry.content.c_str());
        cJSON_AddNumberToObject(item, "r", static_cast<double>(entry.remind_at));
        cJSON_AddBoolToObject(item, "d", entry.reminded);
        cJSON_AddItemToArray(array, item);
    }
    char *printed = cJSON_PrintUnformatted(array);
    std::string result = printed ? printed : "[]";
    cJSON_free(printed);
    cJSON_Delete(array);
    return result;
}

bool MemoList::from_json(const std::string &json) {
    cJSON *array = cJSON_Parse(json.c_str());
    if (!cJSON_IsArray(array)) {
        cJSON_Delete(array);
        return false;
    }
    std::vector<Item> restored;
    cJSON *item = nullptr;
    cJSON_ArrayForEach(item, array) {
        if (!cJSON_IsObject(item)) continue;
        const cJSON *time = cJSON_GetObjectItem(item, "t");
        const cJSON *content = cJSON_GetObjectItem(item, "c");
        if (!cJSON_IsString(time) || !cJSON_IsString(content) ||
            !valid_time_label(time->valuestring) || !content->valuestring[0]) continue;
        if (static_cast<int>(restored.size()) >= kMaxItems) break;
        Item restored_item{time->valuestring, content->valuestring};
        const cJSON *remind_at = cJSON_GetObjectItem(item, "r");
        const cJSON *reminded = cJSON_GetObjectItem(item, "d");
        if (cJSON_IsNumber(remind_at)) restored_item.remind_at = static_cast<int64_t>(remind_at->valuedouble);
        if (cJSON_IsBool(reminded)) restored_item.reminded = cJSON_IsTrue(reminded);
        restored.push_back(std::move(restored_item));
    }
    items_ = std::move(restored);
    cJSON_Delete(array);
    return true;
}

}  // namespace memo
