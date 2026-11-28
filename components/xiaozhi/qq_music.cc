// QQ 音乐播放：板子直接完成搜索、取播放链接、启动 MP3 流播放，不依赖电脑端服务。
// 会员 Cookie 由 qq_music_cookie.h 提供（本地生成、已 gitignore），缺省时只能尝试免登录歌曲。
#include "qq_music.h"

#include <esp_log.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <cJSON.h>

#include <cstring>
#include <string>

#include "application.h"
#include "board.h"
#include "display.h"
#include <network_interface.h>
#include "system_info.h"

#if __has_include("qq_music_cookie.h")
#include "qq_music_cookie.h"
#else
#define QQ_MUSIC_COOKIE ""
#endif

#define TAG "QQMusic"

namespace {

// 一次性搜索任务复用同一块 PSRAM 栈，避免反复在内部 RAM 创建大栈任务。
StackType_t* search_task_stack = nullptr;
StaticTask_t search_task_tcb;
TaskHandle_t search_task_handle = nullptr;

std::string UrlEncode(const std::string& input) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 3);
    for (unsigned char c : input) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

// Cookie 里的 uin 可能是 "o123456789" 形式，只保留数字。
std::string ExtractUin(const std::string& cookie) {
    auto pos = cookie.find("uin=");
    if (pos == std::string::npos) {
        return "0";
    }
    pos += 4;
    std::string uin;
    while (pos < cookie.size() && cookie[pos] != ';') {
        if (isdigit(static_cast<unsigned char>(cookie[pos]))) {
            uin += cookie[pos];
        }
        ++pos;
    }
    return uin.empty() ? "0" : uin;
}

// 响应体读进 PSRAM，避免大 JSON 占用内部 RAM。cJSON 节点本身仍在内部 RAM，
// 所以搜索只取 1 条结果控制节点规模。
char* ReadBodyToPsram(Http* http) {
    size_t capacity = 64 * 1024;
    char* buffer = static_cast<char*>(heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM));
    if (buffer == nullptr) {
        ESP_LOGE(TAG, "PSRAM 响应缓冲分配失败");
        return nullptr;
    }
    size_t used = 0;
    while (used + 1 < capacity) {
        int n = http->Read(buffer + used, capacity - used - 1);
        if (n <= 0) {
            break;
        }
        used += static_cast<size_t>(n);
    }
    buffer[used] = '\0';
    return buffer;
}

void SetCommonHeaders(Http* http) {
    http->SetHeader("User-Agent", SystemInfo::GetUserAgent());
    http->SetHeader("Referer", "https://y.qq.com");
    if (strlen(QQ_MUSIC_COOKIE) > 0) {
        http->SetHeader("Cookie", QQ_MUSIC_COOKIE);
    }
    http->SetTimeout(15000);
}

// 搜索关键词，返回是否找到，输出 songmid/歌名/歌手。
bool SearchSong(const std::string& keyword, std::string& songmid, std::string& title, std::string& artist,
                std::string& error) {
    auto& board = Board::GetInstance();
    auto http = board.GetNetwork()->CreateHttp(5);
    SetCommonHeaders(http.get());
    std::string url =
        "https://c.y.qq.com/soso/fcgi-bin/client_search_cp?format=json&n=1&p=1&w=" +
        UrlEncode(keyword) + "&cr=1&g_tk=5381&t=0";
    if (!http->Open("GET", url) || http->GetStatusCode() != 200) {
        error = "QQ 音乐搜索请求失败";
        http->Close();
        return false;
    }
    char* body = ReadBodyToPsram(http.get());
    http->Close();
    if (body == nullptr) {
        error = "搜索响应缓冲分配失败";
        return false;
    }
    cJSON* root = cJSON_Parse(body);
    heap_caps_free(body);
    if (root == nullptr) {
        error = "搜索响应解析失败";
        return false;
    }
    bool found = false;
    cJSON* list = cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(root, "data"), "song"), "list");
    if (cJSON_IsArray(list) && cJSON_GetArraySize(list) > 0) {
        cJSON* song = cJSON_GetArrayItem(list, 0);
        cJSON* mid = cJSON_GetObjectItem(song, "songmid");
        cJSON* name = cJSON_GetObjectItem(song, "songname");
        if (cJSON_IsString(mid) && cJSON_IsString(name)) {
            songmid = mid->valuestring;
            title = name->valuestring;
            cJSON* singers = cJSON_GetObjectItem(song, "singer");
            if (cJSON_IsArray(singers)) {
                cJSON* singer = nullptr;
                cJSON_ArrayForEach(singer, singers) {
                    cJSON* singer_name = cJSON_GetObjectItem(singer, "name");
                    if (cJSON_IsString(singer_name)) {
                        if (!artist.empty()) {
                            artist += "/";
                        }
                        artist += singer_name->valuestring;
                    }
                }
            }
            found = true;
        }
    }
    cJSON_Delete(root);
    if (!found) {
        error = "QQ 音乐没有搜到相关歌曲";
    }
    return found;
}

// 用 songmid 换 MP3 播放直链（与 QQMusicApi /song/urls 相同的老 vkey 接口，无需签名）。
bool GetPlayUrl(const std::string& songmid, std::string& play_url, std::string& error) {
    auto& board = Board::GetInstance();
    auto http = board.GetNetwork()->CreateHttp(5);
    SetCommonHeaders(http.get());
    std::string uin = ExtractUin(QQ_MUSIC_COOKIE);
    std::string url =
        "https://u.y.qq.com/cgi-bin/musicu.fcg?-=getplaysongvkey&g_tk=5381&loginUin=" + uin +
        "&hostUin=0&format=json&inCharset=utf8&outCharset=utf-8&notice=0&platform=yqq.json&needNewCode=0"
        "&data=%7B\"req_0\"%3A%7B\"module\"%3A\"vkey.GetVkeyServer\"%2C\"method\"%3A\"CgiGetVkey\"%2C"
        "\"param\"%3A%7B\"guid\"%3A\"2796982635\"%2C\"songmid\"%3A%5B%22" + songmid + "%22%5D%2C"
        "\"songtype\"%3A%5B0%5D%2C\"uin\"%3A%22" + uin + "%22%2C\"loginflag\"%3A1%2C\"platform\"%3A%2220%22%7D%7D%2C"
        "\"comm\"%3A%7B\"uin\"%3A" + uin + "%2C\"format\"%3A\"json\"%2C\"ct\"%3A24%2C\"cv\"%3A0%7D%7D";
    if (!http->Open("GET", url) || http->GetStatusCode() != 200) {
        error = "获取播放链接请求失败";
        http->Close();
        return false;
    }
    char* body = ReadBodyToPsram(http.get());
    http->Close();
    if (body == nullptr) {
        error = "播放链接响应缓冲分配失败";
        return false;
    }
    cJSON* root = cJSON_Parse(body);
    heap_caps_free(body);
    if (root == nullptr) {
        error = "播放链接响应解析失败";
        return false;
    }
    bool ok = false;
    cJSON* req0 = cJSON_GetObjectItem(root, "req_0");
    cJSON* data = cJSON_GetObjectItem(req0, "data");
    cJSON* midinfo = cJSON_GetObjectItem(data, "midurlinfo");
    cJSON* sip = cJSON_GetObjectItem(data, "sip");
    if (cJSON_IsArray(midinfo) && cJSON_GetArraySize(midinfo) > 0 && cJSON_IsArray(sip) &&
        cJSON_GetArraySize(sip) > 0) {
        cJSON* purl = cJSON_GetObjectItem(cJSON_GetArrayItem(midinfo, 0), "purl");
        if (cJSON_IsString(purl) && strlen(purl->valuestring) > 0) {
            std::string domain;
            cJSON* item = nullptr;
            cJSON_ArrayForEach(item, sip) {
                if (cJSON_IsString(item)) {
                    if (domain.empty()) {
                        domain = item->valuestring;
                    }
                    if (strncmp(item->valuestring, "http://ws", 9) != 0) {
                        domain = item->valuestring;
                        break;
                    }
                }
            }
            play_url = domain + purl->valuestring;
            ok = true;
        }
    }
    cJSON_Delete(root);
    if (!ok) {
        error = strlen(QQ_MUSIC_COOKIE) > 0
                    ? "该歌曲无可用播放链接（可能无版权，或会员 Cookie 已过期）"
                    : "该歌曲需要会员 Cookie，请先用 set_cookie.py 生成配置并重烧固件";
    }
    return ok;
}

void SearchAndPlayTask(void* arg) {
    std::string keyword(static_cast<const char*>(arg));
    auto* app = &Application::GetInstance();
    auto display = Board::GetInstance().GetDisplay();

    // 等 TTS 说完再发 TLS 请求：语音播放与第三条 TLS 并发会把内部 RAM 耗尽
    // （实测最低 824 字节，TLS 收包与语音 UDP 发送一起失败）。最多等 30 秒。
    for (int i = 0; i < 60; ++i) {
        if (app->GetDeviceState() != kDeviceStateSpeaking &&
            heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >= 12 * 1024) {
            break;
        }
        if (i == 0) {
            display->ShowNotification("等待语音结束后搜索 QQ 音乐...");
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    std::string songmid, title, artist, error;
    bool ok = SearchSong(keyword, songmid, title, artist, error);
    std::string play_url;
    if (ok) {
        ok = GetPlayUrl(songmid, play_url, error);
    }
    if (ok) {
        ESP_LOGI(TAG, "播放: %s - %s", title.c_str(), artist.c_str());
        if (!app->PlayMusicFromUrl(play_url, title, artist, "", "")) {
            display->ShowNotification("音乐播放启动失败");
        }
    } else {
        ESP_LOGW(TAG, "QQ 音乐播放失败: %s", error.c_str());
        display->ShowNotification(error.c_str());
    }

    search_task_handle = nullptr;
    vTaskDelete(nullptr);
}

}  // namespace

bool QqMusicPlayAsync(const std::string& keyword) {
    if (search_task_handle != nullptr) {
        return false;
    }
    if (search_task_stack == nullptr) {
        search_task_stack = static_cast<StackType_t*>(heap_caps_malloc(8192, MALLOC_CAP_SPIRAM));
        if (search_task_stack == nullptr) {
            ESP_LOGE(TAG, "搜索任务栈分配失败");
            return false;
        }
    }
    static char keyword_buffer[256];
    strlcpy(keyword_buffer, keyword.c_str(), sizeof(keyword_buffer));
    search_task_handle = xTaskCreateStatic(SearchAndPlayTask, "QQMusic", 8192, keyword_buffer, 2,
                                           search_task_stack, &search_task_tcb);
    return search_task_handle != nullptr;
}