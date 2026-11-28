#pragma once

#include <string>

// 异步搜索 QQ 音乐并播放最匹配的一首（搜索、取链、播放全部在板子上完成）。
// 返回 false 表示上一个搜索任务仍在进行。
// 结果通过 Display::ShowNotification 反馈，播放失败原因由播放任务自身上报。
bool QqMusicPlayAsync(const std::string& keyword);