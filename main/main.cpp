#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/time.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "battery.h"
#include "canvas.h"
#include "dashboard.h"
#include "display_bsp.h"
#include "network.h"
#include "panel_data.h"
#include "panel_utils.h"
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

void flush_display() {
    panel::render_dashboard(canvas, data);
    display->RLCD_ColorClear(ColorWhite);
    for (int y = 0; y < panel::Canvas::kHeight; ++y) {
        for (int x = 0; x < panel::Canvas::kWidth; ++x) {
            display->RLCD_SetPixel(x, y, canvas.pixel(x, y) ? ColorBlack : ColorWhite);
        }
    }
    display->RLCD_Display();
    ESP_LOGI(kTag, "Dashboard rendered (%u black pixels)",
             static_cast<unsigned>(canvas.black_count()));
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

    if (panel_network::wifi_configured()) {
        panel_network::start_wifi();
        if (panel_network::wait_for_wifi(20000)) {
            data.wifi_strength = panel_network::signal_bars();
            if (panel_network::sync_time(15000)) update_clock_from_system();
            if (panel_network::fetch_panel_data(data)) ESP_LOGI(kTag, "Remote panel data applied");
        } else {
            ESP_LOGW(kTag, "Wi-Fi connection timed out; keeping local panel data");
        }
    } else {
        ESP_LOGW(kTag, "Wi-Fi/data endpoint not configured; showing local panel data");
    }
    data.wifi_strength = panel_network::signal_bars();
    sample_sensor();
    sample_battery();
    flush_display();

    int64_t last_fetch = esp_timer_get_time() / 1000000;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(60000));
        panel::tick_panel(data, 60);
        update_clock_from_system();
        data.wifi_strength = panel_network::signal_bars();
        if (!panel_network::wifi_connected()) panel::clear_network_data(data);
        const int64_t now = esp_timer_get_time() / 1000000;
        if (now - last_fetch >= 300) {
            panel_network::fetch_panel_data(data);
            last_fetch = now;
        }
        sample_sensor();
        sample_battery();
        flush_display();
    }
}
