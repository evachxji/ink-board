#include <cstdio>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <sys/time.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "reminder_sound.h"
#include "application.h"
#include "board.h"
#include "display.h"

#include <cmath>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"

#include "battery.h"
#include "esp_heap_caps.h"
#include "canvas.h"
#include "dashboard.h"
#include "display_bsp.h"
#include "network.h"
#include "panel_data.h"
#include "panel_utils.h"
#include "refresh_schedule.h"
#include "shtc3.h"
#include "application.h"
#include "board.h"
#include "xiaozhi_board.h"
#include "xiaozhi_ui.h"
#include "settings.h"

namespace {
const char *kTag = "ink_board";
EXT_RAM_BSS_ATTR panel::Canvas canvas;  // 15KB framebuffer 放 PSRAM，给语音/TLS 让出内部 RAM
panel::PanelData data;
DisplayPort *display = nullptr;
Shtc3 sensor;
Battery battery;
bool sensor_have_reading = false;
bool battery_have_reading = false;
EventGroupHandle_t key_events = nullptr;
SemaphoreHandle_t display_mutex = nullptr;
void check_memo_reminders();

SemaphoreHandle_t memo_mutex = nullptr;
const int kKeyEventBit = BIT0;

void update_clock_from_system();

const uint32_t kRegionStatus = 1U << 0;
const uint32_t kRegionWeather = 1U << 1;
const uint32_t kRegionGold = 1U << 2;
const uint32_t kRegionKimi01 = 1U << 3;
const uint32_t kRegionKimi02 = 1U << 4;
const uint32_t kRegionIndices = 1U << 5;
const uint32_t kRegionBreadth = 1U << 6;
const uint32_t kRegionChat = 1U << 7;
const uint32_t kRegionNetwork = kRegionWeather | kRegionGold | kRegionKimi01 |
                                kRegionKimi02 | kRegionIndices | kRegionBreadth;
const uint32_t kRegionMinute = kRegionStatus | kRegionWeather |
                               kRegionKimi01 | kRegionKimi02;

struct DashboardRegion {
    uint32_t mask;
    const char *name;
    int x0, y0, x1, y1;
};

const DashboardRegion kDashboardRegions[] = {
    {kRegionStatus, "status", 0, 0, 399, 35},
    {kRegionWeather, "weather/sensor", 8, 42, 145, 109},
    {kRegionGold, "gold", 150, 42, 246, 109},
    {kRegionKimi01, "Kimi 01", 256, 36, 399, 164},
    {kRegionKimi02, "Kimi 02", 256, 165, 399, 299},
    {kRegionIndices, "indices", 8, 120, 246, 210},
    {kRegionBreadth, "breadth", 8, 212, 246, 299},
    {kRegionChat, "chat", 0, 216, 399, 299},
};

void paint_display_buffer() {
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    panel::render_dashboard(canvas, data);
    xSemaphoreGive(memo_mutex);
    display->RLCD_ColorClear(ColorWhite);
    for (int y = 0; y < panel::Canvas::kHeight; ++y) {
        for (int x = 0; x < panel::Canvas::kWidth; ++x) {
            display->RLCD_SetPixel(x, y, canvas.pixel(x, y) ? ColorBlack : ColorWhite);
        }
    }
}

void flush_display() {
    xSemaphoreTake(display_mutex, portMAX_DELAY);
    paint_display_buffer();
    display->RLCD_Display();
    ESP_LOGI(kTag, "Dashboard rendered (%u black pixels)",
             static_cast<unsigned>(canvas.black_count()));
    xSemaphoreGive(display_mutex);
}

void flush_display_regions(uint32_t mask) {
    if (!mask) return;
    xSemaphoreTake(display_mutex, portMAX_DELAY);
    paint_display_buffer();
    for (const auto &region : kDashboardRegions) {
        if ((mask & region.mask) &&
            display->RLCD_DisplayRegion(region.x0, region.y0, region.x1, region.y1))
            ESP_LOGI(kTag, "Dashboard region: %s", region.name);
    }
    xSemaphoreGive(display_mutex);
}

void on_fetch_region(panel_network::FetchRegion region, void *) {
    using panel_network::FetchRegion;
    switch (region) {
        case FetchRegion::kWeather: flush_display_regions(kRegionWeather); break;
        case FetchRegion::kMarket: flush_display_regions(kRegionGold | kRegionIndices); break;
        case FetchRegion::kBreadth: flush_display_regions(kRegionBreadth); break;
        case FetchRegion::kKimi01: flush_display_regions(kRegionKimi01); break;
        case FetchRegion::kKimi02: flush_display_regions(kRegionKimi02); break;
        case FetchRegion::kAll: flush_display_regions(kRegionNetwork); break;
        case FetchRegion::kTime:
            update_clock_from_system();
            flush_display_regions(kRegionStatus);
            break;
    }
}

void key_task(void *) {
    gpio_config_t config = {};
    config.pin_bit_mask = 1ULL << 18;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&config));
    KeyDebounce debounce;
    for (;;) {
        if (debounce.update(gpio_get_level(GPIO_NUM_18) == 0,
                            static_cast<uint32_t>(xTaskGetTickCount() * portTICK_PERIOD_MS)))
            xEventGroupSetBits(key_events, kKeyEventBit);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void start_key_task() {
    key_events = xEventGroupCreate();
    if (!key_events || xTaskCreate(key_task, "KEY", 3072, nullptr, 2, nullptr) != pdPASS)
        ESP_LOGE(kTag, "KEY task initialization failed");
}

bool consume_key_event() {
    if (!key_events || !(xEventGroupGetBits(key_events) & kKeyEventBit)) return false;
    xEventGroupClearBits(key_events, kKeyEventBit);
    return true;
}


void sample_sensor() {
    float temperature = 0, humidity = 0;
    if (sensor.read(temperature, humidity)) {
        data.temperature = static_cast<int>(temperature >= 0 ? temperature + 0.5f : temperature - 0.5f);
        data.humidity = static_cast<int>(humidity + 0.5f);
        if (data.humidity < 0) data.humidity = 0;
        if (data.humidity > 100) data.humidity = 100;
        data.sensor_valid = true;
        sensor_have_reading = true;
        ESP_LOGI(kTag, "SHTC3: %.2f C, %.2f %%RH", temperature, humidity);
    } else {
        data.sensor_valid = sensor_have_reading;
        ESP_LOGW(kTag, "SHTC3 read failed; %s", sensor_have_reading ? "keeping last reading" : "no reading available");
    }
}

void sample_battery() {
    int millivolts = 0;
    if (battery.read_millivolts(millivolts)) {
        data.battery_percent = panel::battery_percent_from_mv(millivolts);
        battery_have_reading = true;
        ESP_LOGI(kTag, "Battery: %d mV, %d%%", millivolts, data.battery_percent);
    } else {
        if (!battery_have_reading) data.battery_percent = -1;
        ESP_LOGW(kTag, "Battery read failed; %s", battery_have_reading ? "keeping last reading" : "no reading available");
    }
}

void update_clock_from_system() {
    const time_t now = time(nullptr);
    std::tm local = {};
    localtime_r(&now, &local);
    if (local.tm_year + 1900 >= 2024) panel::set_panel_clock(data, local);
}

void use_compile_time_fallback() {
    setenv("TZ", "CST-8", 1);
    tzset();
    static const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char month[4] = {};
    std::tm build = {};
    std::sscanf(__DATE__, "%3s %d %d", month, &build.tm_mday, &build.tm_year);
    std::sscanf(__TIME__, "%d:%d:%d", &build.tm_hour, &build.tm_min, &build.tm_sec);
    const char *found = std::strstr(months, month);
    build.tm_mon = found ? static_cast<int>((found - months) / 3) : 0;
    build.tm_year -= 1900;
    build.tm_isdst = -1;
    const time_t seconds = mktime(&build);
    timeval tv = {};
    tv.tv_sec = seconds;
    settimeofday(&tv, nullptr);
    update_clock_from_system();
}

void panel_task(void *) {
    if (panel_network::wait_for_wifi(20000)) {
        data.wifi_strength = panel_network::signal_bars();
        flush_display_regions(kRegionStatus);
        if (panel_network::fetch_panel_data(data, on_fetch_region, nullptr, true))
            ESP_LOGI(kTag, "Remote panel data applied");
    } else {
        ESP_LOGW(kTag, "Wi-Fi connection timed out; keeping local panel data");
    }
    data.wifi_strength = panel_network::signal_bars();
    sample_sensor();
    sample_battery();
    flush_display_regions(kRegionStatus | kRegionWeather);

    int64_t last_fetch = esp_timer_get_time() / 1000000;
    int64_t last_minute = last_fetch;
    bool wifi_was_connected = panel_network::wifi_connected();
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(25));
        if (consume_key_event()) {
            ESP_LOGI(kTag, "KEY pressed: refreshing all network services");
            xSemaphoreTake(memo_mutex, portMAX_DELAY);
            panel::toggle_right_mode(data);
            const panel::RightMode right_mode = data.right_mode;
            xSemaphoreGive(memo_mutex);
            flush_display_regions(kRegionKimi01 | kRegionKimi02);
            ESP_LOGI(kTag, "Right view: %s", right_mode == panel::RightMode::kMemo ? "memo" : "Kimi");
            if (panel_network::wifi_connected()) {
                panel_network::fetch_panel_data(data, on_fetch_region, nullptr, true, false);
                wifi_was_connected = panel_network::wifi_connected();
            } else {
                data.weather_valid = false;
                flush_display_regions(kRegionWeather);
            }
        }

        int64_t now = esp_timer_get_time() / 1000000;
        if (now - last_minute >= 60) {
            last_minute += 60;
            panel::tick_panel(data, 60);
            update_clock_from_system();
            check_memo_reminders();
            const bool wifi_now_connected = panel_network::wifi_connected();
            data.wifi_strength = panel_network::signal_bars();
            if (!wifi_now_connected && wifi_was_connected) {
                panel::clear_network_data(data);
                flush_display_regions(kRegionNetwork);
            }
            wifi_was_connected = wifi_now_connected;
            sample_sensor();
            sample_battery();
            flush_display_regions(kRegionMinute);
        }

        now = esp_timer_get_time() / 1000000;
        if (now - last_fetch >= 300) {
            panel_network::fetch_panel_data(data, on_fetch_region);
            wifi_was_connected = panel_network::wifi_connected();
            last_fetch = esp_timer_get_time() / 1000000;
        }
    }
}
}

extern "C" void app_main(void) {
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs);

    display_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(display_mutex ? ESP_OK : ESP_ERR_NO_MEM);
    memo_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(memo_mutex ? ESP_OK : ESP_ERR_NO_MEM);
    panel_network::start_weather_worker();
    Board::GetInstance();

    static DisplayPort rlcd(12, 11, 5, 40, 41, panel::Canvas::kWidth, panel::Canvas::kHeight);
    display = &rlcd;
    rlcd.RLCD_Init();
    data = panel::demo_panel_data();
    {
        Settings settings("memo", false);
        data.memos.from_json(settings.GetString("items", "[]"));
    }
    use_compile_time_fallback();
    if (!sensor.init(xiaozhi_board_i2c_bus())) {
        data.sensor_valid = false;
        ESP_LOGW(kTag, "SHTC3 initialization failed");
    }
    sample_sensor();
    if (!battery.init()) {
        data.battery_percent = -1;
        ESP_LOGW(kTag, "Battery ADC initialization failed");
    }
    sample_battery();
    flush_display();
    start_key_task();

    ESP_ERROR_CHECK(xTaskCreate(panel_task, "panel", 8192, nullptr, 3, nullptr) == pdPASS
                        ? ESP_OK : ESP_FAIL);
    auto &app = Application::GetInstance();
    app.Initialize();
    app.Run();
}

void xiaozhi_ui_set_chat_message(panel::ChatRole role, const char *content) {
    panel::set_chat_message(data, role, content);
    if (data.chat.visible) flush_display_regions(kRegionChat);
}

void xiaozhi_ui_clear_chat_messages() {
    const bool was_visible = data.chat.visible;
    panel::clear_chat_messages(data);
    if (was_visible) flush_display_regions(kRegionChat);
}

namespace {
void save_memos_locked() {
    Settings settings("memo", true);
    settings.SetString("items", data.memos.to_json());
    data.right_mode = panel::RightMode::kMemo;
}

void flush_memos() {
    flush_display_regions(kRegionKimi01 | kRegionKimi02);
}
// 到点待办：切待办页 + 屏幕通知；空闲时请求云端复述提醒，
// 云端开始播报后先插入提示音再由小智音色承接，超时仅播提示音。


void play_reminder_sound() {
    Application::GetInstance().PlaySound(
        std::string_view(reinterpret_cast<const char*>(kReminderSoundOgg), kReminderSoundOggSize));
}

void check_memo_reminders() {
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    const int due = data.memos.next_due_index(static_cast<int64_t>(::time(nullptr)));
    if (due < 0) {
        xSemaphoreGive(memo_mutex);
        return;
    }
    data.memos.mark_reminded(due);
    const std::string content = data.memos.at(due).content;
    save_memos_locked();
    xSemaphoreGive(memo_mutex);
    flush_memos();
    ESP_LOGI(kTag, "Memo reminder due: %s", content.c_str());

    auto &app = Application::GetInstance();
    auto display = Board::GetInstance().GetDisplay();
    display->ShowNotification(("待办提醒: " + content).c_str(), 10000);

    // 播放音乐时只显示提醒，避免与音乐输出争用 codec；其余情况直接播放提示音。
    if (app.IsMusicPlaying()) return;
    play_reminder_sound();
}


}

std::string xiaozhi_ui_memo_add(const std::string &content, const std::string &time, const std::string &date) {
    int64_t remind_at = 0;
    if (!time.empty()) {
        remind_at = memo::make_remind_at(date, time, static_cast<int64_t>(::time(nullptr)));
        if (remind_at < 0) return "时间或日期格式无效：时间用 HH:MM，日期用 YYYY-MM-DD 或留空";
    }
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    const memo::MemoError error = data.memos.add(content, time, remind_at);
    if (error != memo::MemoError::kNone) {
        xSemaphoreGive(memo_mutex);
        if (error == memo::MemoError::kEmptyContent) return "待办内容不能为空";
        if (error == memo::MemoError::kInvalidTime)
            return "时间格式无效：请使用 HH:MM（24小时制），例如 07:30、15:00";
        return "待办已满（最多10条），请先完成或清除一些";
    }
    const int count = data.memos.count();
    save_memos_locked();
    xSemaphoreGive(memo_mutex);
    flush_memos();
    ESP_LOGI(kTag, "Memo added: count=%d", count);
    std::string result = "已添加待办: " + content + "（共" + std::to_string(count) + "条）";
    if (remind_at > 0) {
        const std::time_t remind_t = static_cast<std::time_t>(remind_at);
        char label[32];
        std::strftime(label, sizeof(label), "%Y-%m-%d %H:%M", std::localtime(&remind_t));
        result += "，将于 " + std::string(label) + " 响铃提醒";
    }
    return result;
}

std::string xiaozhi_ui_memo_now() {
    const std::time_t now = ::time(nullptr);
    char label[40];
    std::strftime(label, sizeof(label), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    return "设备当前日期时间: " + std::string(label);
}



std::string xiaozhi_ui_memo_list() {
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    std::string result = data.memos.count() == 0 ? "当前没有待办" : "当前待办列表:\n";
    for (int i = 0; i < data.memos.count(); ++i) {
        const auto &entry = data.memos.at(i);
        result += std::to_string(i + 1) + ". ";
        if (!entry.time.empty()) result += entry.time + " ";
        result += entry.content + "\n";
    }
    data.right_mode = panel::RightMode::kMemo;
    xSemaphoreGive(memo_mutex);
    flush_memos();
    return result;
}

std::string xiaozhi_ui_memo_done(int index) {
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    if (index < 1 || index > data.memos.count()) {
        const int count = data.memos.count();
        xSemaphoreGive(memo_mutex);
        return count == 0 ? "待办列表为空" : "序号无效，当前共" + std::to_string(count) + "条待办";
    }
    const std::string removed = data.memos.at(index - 1).content;
    data.memos.remove(index);
    save_memos_locked();
    xSemaphoreGive(memo_mutex);
    flush_memos();
    ESP_LOGI(kTag, "Memo done");
    return "已完成待办: " + removed;
}

std::string xiaozhi_ui_memo_clear() {
    xSemaphoreTake(memo_mutex, portMAX_DELAY);
    data.memos.clear();
    save_memos_locked();
    xSemaphoreGive(memo_mutex);
    flush_memos();
    ESP_LOGI(kTag, "All memos cleared");
    return "所有待办已清除";
}
