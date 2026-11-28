#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace memo {

constexpr int kMaxItems = 10;

enum class MemoError { kNone, kEmptyContent, kInvalidTime, kFull };

struct Item {
    std::string time;
    std::string content;
    int64_t remind_at = 0;  // 本地 epoch 秒，0=仅展示不提醒
    bool reminded = false;

    Item() = default;
    Item(std::string t, std::string c) : time(std::move(t)), content(std::move(c)) {}
};

class MemoList {
public:
    int count() const { return static_cast<int>(items_.size()); }
    const Item &at(int index) const;
    MemoError add(const std::string &content, const std::string &time, int64_t remind_at = 0);
    // 首个已到提醒时间且未提醒的下标，无则 -1。
    int next_due_index(int64_t now) const;
    void mark_reminded(int index);
    bool remove(int one_based_index);
    void clear() { items_.clear(); }
    std::string to_json() const;
    bool from_json(const std::string &json);

private:
    std::vector<Item> items_;
};

bool valid_time_label(const std::string &time);
// date(YYYY-MM-DD，空=今天) + time(HH:MM) 转本地 epoch 秒；date 为空且时刻已过则顺延明天。
// 格式无效返回 -1。now 用于判断是否已过，便于测试。
int64_t make_remind_at(const std::string &date, const std::string &time, int64_t now);

}  // namespace memo
