#include <cstdio>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <sys/time.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "battery.h"
#include "canvas.h"
#include "dashboard.h"
#include "display_bsp.h"
#include "network.h"
#include "panel_data.h"
#include "panel_utils.h"
#include "refresh_schedule.h"
#include "shtc3.h"

namespace {
const char *kTag = "ink_board";
panel::Canvas canvas;
panel::PanelData data;
DisplayPort *display = nullptr;
Shtc3 sensor;
Battery battery;
bool sensor_have_reading = false;
bool battery_have_reading = false;
EventGroupHandle_t key_events = nullptr;
const int kKeyEventBit = BIT0;

void update_clock_from_system();

const uint32_t kRegionStatus = 1U << 0;
const uint32_t kRegionWeather = 1U << 1;
const uint32_t kRegionGold = 1U << 2;
const uint32_t kRegionKimi01 = 1U << 3;
const uint32_t kRegionKimi02 = 1U << 4;
const uint32_t kRegionIndices = 1U << 5;
const uint32_t kRegionBreadth = 1U << 6;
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
};

void paint_display_buffer() {
    panel::render_dashboard(canvas, data);
    display->RLCD_ColorClear(ColorWhite);
    for (int y = 0; y < panel::Canvas::kHeight; ++y) {
        for (int x = 0; x < panel::Canvas::kWidth; ++x) {
            display->RLCD_SetPixel(x, y, canvas.pixel(x, y) ? ColorBlack : ColorWhite);
        }
    }
}

void flush_display() {
    paint_display_buffer();
    display->RLCD_Display();
    ESP_LOGI(kTag, "Dashboard rendered (%u black pixels)",
             static_cast<unsigned>(canvas.black_count()));
}

void flush_display_regions(uint32_t mask) {
    if (!mask) return;
    paint_display_buffer();
    for (const auto &region : kDashboardRegions) {
        if ((mask & region.mask) &&
            display->RLCD_DisplayRegion(region.x0, region.y0, region.x1, region.y1))
            ESP_LOGI(kTag, "Dashboard region: %s", region.name);
    }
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
}

extern "C" void app_main(void) {
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs);

    static DisplayPort rlcd(12, 11, 5, 40, 41, panel::Canvas::kWidth, panel::Canvas::kHeight);
    display = &rlcd;
    rlcd.RLCD_Init();
    data = panel::demo_panel_data();
    use_compile_time_fallback();
    if (!sensor.init()) {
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

    if (panel_network::wifi_configured()) {
        panel_network::start_wifi();
        if (panel_network::wait_for_wifi(20000)) {
            data.wifi_strength = panel_network::signal_bars();
            flush_display_regions(kRegionStatus);
            if (panel_network::fetch_panel_data(data, on_fetch_region, nullptr, true))
                ESP_LOGI(kTag, "Remote panel data applied");
        } else {
            ESP_LOGW(kTag, "Wi-Fi connection timed out; keeping local panel data");
        }
    } else {
        ESP_LOGW(kTag, "Wi-Fi/data endpoint not configured; showing local panel data");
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
            ESP_LOGI(kTag, "KEY pressed: refreshing IP location and weather");
            if (panel_network::wifi_connected()) {
                panel_network::fetch_panel_data(data, on_fetch_region, nullptr, true, true);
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
