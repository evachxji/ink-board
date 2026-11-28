#include "network.h"

#include "application.h"

#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <cstring>
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "config.h"
#include "panel_config.h"
#include "panel_json.h"
#include "provider_json.h"
#include "panel_utils.h"
#include "refresh_schedule.h"
#include "wifi_manager.h"

namespace panel_network {
namespace {
const char *kTag = "network";
bool sntp_started = false;

struct ResponseBuffer {
    char *data;
    size_t length;
    size_t capacity;
    bool overflow;
};

esp_err_t http_event(esp_http_client_event_t *event) {
    ResponseBuffer *response = static_cast<ResponseBuffer *>(event->user_data);
    if (!response || event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
    if (response->length + event->data_len >= response->capacity) {
        response->overflow = true;
        return ESP_OK;
    }
    std::memcpy(response->data + response->length, event->data, event->data_len);
    response->length += event->data_len;
    return ESP_OK;
}
}

bool wifi_configured() { return true; }

bool wait_for_wifi(uint32_t timeout_ms) {
    auto &wifi = WifiManager::GetInstance();
    const TickType_t start = xTaskGetTickCount();
    while (!wifi.IsConnected() && xTaskGetTickCount() - start <= pdMS_TO_TICKS(timeout_ms))
        vTaskDelay(pdMS_TO_TICKS(100));
    return wifi.IsConnected();
}

bool wifi_connected() {
    return WifiManager::GetInstance().IsConnected();
}

int signal_bars() {
    if (!wifi_connected()) return 0;
    return panel::wifi_bars(WifiManager::GetInstance().GetRssi());
}

bool sync_time(uint32_t timeout_ms) {
    if (!wifi_connected()) return false;
    setenv("TZ", "CST-8", 1);
    tzset();
    if (!sntp_started) {
        esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
        esp_sntp_setservername(0, const_cast<char *>("ntp.aliyun.com"));
        esp_sntp_setservername(1, const_cast<char *>("pool.ntp.org"));
        esp_sntp_init();
        sntp_started = true;
    } else {
        esp_sntp_restart();
    }
    const TickType_t start = xTaskGetTickCount();
    while (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
        if (xTaskGetTickCount() - start > pdMS_TO_TICKS(timeout_ms)) return false;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return true;
}

bool request_json(const char *label, const char *url, const char *key, ResponseBuffer &response,
                  esp_err_t *error_out = nullptr) {
    response.length = 0;
    response.overflow = false;
    esp_http_client_config_t config = {};
    config.url = url;
    config.event_handler = http_event;
    config.user_data = &response;
    config.timeout_ms = 12000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return false;
    const int64_t started_us = esp_timer_get_time();
    esp_http_client_set_header(client, "Accept", "application/json");
    if (key && std::strlen(key) > 0) {
        char authorization[384];
        const int written = std::snprintf(authorization, sizeof(authorization), "Bearer %s", key);
        if (written > 0 && static_cast<size_t>(written) < sizeof(authorization))
            esp_http_client_set_header(client, "Authorization", authorization);
        else
            ESP_LOGW(kTag, "%s key too long; request will be unauthenticated", label);
    }
    const esp_err_t result = esp_http_client_perform(client);
    if (error_out) *error_out = result;
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    const bool ok = result == ESP_OK && status == 200 && !response.overflow && response.length > 0;
    if (ok) {
        response.data[response.length] = '\0';
        ESP_LOGI(kTag, "%s request: %u ms, %u bytes", label,
                 static_cast<unsigned>((esp_timer_get_time() - started_us) / 1000),
                 static_cast<unsigned>(response.length));
    } else ESP_LOGW(kTag, "%s refresh failed (result=%d, status=%d, bytes=%u, overflow=%d)",
                  label, static_cast<int>(result), status, static_cast<unsigned>(response.length),
                  response.overflow ? 1 : 0);
    return ok;
}

namespace {
struct FetchMessage {
    FetchRegion region;
    char *json;
    bool ok;
};

int64_t last_sntp_us = 0;
int64_t last_location_us = 0;
double cached_latitude = 0;
double cached_longitude = 0;
bool location_valid = false;

SemaphoreHandle_t weather_request = nullptr;
SemaphoreHandle_t weather_done = nullptr;
TaskHandle_t weather_task_handle = nullptr;
StaticTask_t weather_task_tcb;
bool weather_force_location = false;
char *weather_json = nullptr;

char *request_json_alloc(const char *label, const char *url, const char *key = "") {
    for (int attempt = 0; attempt < 3; ++attempt) {
        ResponseBuffer response = {};
        response.capacity = 16384;
        response.data = static_cast<char *>(heap_caps_malloc(response.capacity, MALLOC_CAP_SPIRAM));
        if (!response.data) return nullptr;
        esp_err_t result = ESP_OK;
        if (request_json(label, url, key, response, &result)) return response.data;
        std::free(response.data);
        if (result != ESP_ERR_HTTP_CONNECT || attempt == 2) return nullptr;
        vTaskDelay(pdMS_TO_TICKS(500 * (attempt + 1)));
    }
    return nullptr;
}

char *request_weather_json(bool force_location) {
    const int64_t now_us = esp_timer_get_time();
    bool have_location = location_valid;
    if (force_location || refresh_due(last_location_us, now_us, kLocationIntervalUs)) {
        have_location = false;
        char *json = request_json_alloc("Location", IP_LOCATION_API_URL);
        double latitude = 0, longitude = 0;
        if (json && panel::parse_ip_location_json(json, latitude, longitude)) {
            cached_latitude = latitude;
            cached_longitude = longitude;
            last_location_us = esp_timer_get_time();
            location_valid = true;
            have_location = true;
            ESP_LOGI(kTag, "IP location updated; next automatic refresh after 24 hours");
        } else {
            location_valid = false;
            ESP_LOGW(kTag, "IP location refresh failed; weather unavailable");
        }
        std::free(json);
    }

    char *json = nullptr;
    if (have_location) {
        char weather_url[512];
        const int written = std::snprintf(weather_url, sizeof(weather_url),
            "%s?latitude=%.6f&longitude=%.6f&current=weather_code&timezone=auto",
            WEATHER_API_URL, cached_latitude, cached_longitude);
        if (written > 0 && static_cast<size_t>(written) < sizeof(weather_url))
            json = request_json_alloc("Weather", weather_url);
    }
    return json;
}

void weather_worker_task(void *) {
    for (;;) {
        xSemaphoreTake(weather_request, portMAX_DELAY);
        weather_json = request_weather_json(weather_force_location);
        xSemaphoreGive(weather_done);
    }
}

bool apply_result(panel::PanelData &data, FetchMessage &message,
                  FetchCallback callback, void *context) {
    bool changed = false;
    switch (message.region) {
        case FetchRegion::kWeather:
            if (message.ok) changed = panel::parse_weather_api_json(message.json, data);
            ESP_LOGI(kTag, "Weather refresh: valid=%d, code=%d", data.weather_valid ? 1 : 0,
                     data.weather_valid ? data.weather_code : -1);
            break;
        case FetchRegion::kMarket:
            if (message.ok) changed = panel::parse_market_api_json(message.json, data);
            break;
        case FetchRegion::kBreadth:
            if (message.ok) changed = panel::parse_breadth_api_json(message.json, data);
            break;
        case FetchRegion::kKimi01:
        case FetchRegion::kKimi02: {
            const int account = message.region == FetchRegion::kKimi01 ? 0 : 1;
            if (message.ok) changed = panel::parse_kimi_api_json(message.json, std::time(nullptr), account, data);
            ESP_LOGI(kTag, "Kimi %02d quota: Slide(valid=%d,remaining=%d,reset=%lus), Week(valid=%d,remaining=%d)",
                     account + 1, data.kimi[account].interval.valid ? 1 : 0,
                     data.kimi[account].interval.percent,
                     static_cast<unsigned long>(data.kimi[account].interval.reset_seconds),
                     data.kimi[account].weekly.valid ? 1 : 0, data.kimi[account].weekly.percent);
            break;
        }
        case FetchRegion::kAll:
            if (message.ok) changed = panel::parse_panel_json(message.json, data);
            break;
        case FetchRegion::kTime:
            break;
    }
    std::free(message.json);
    message.json = nullptr;
    if (callback) callback(message.region, context);
    return changed;
}
}  // namespace

void start_weather_worker() {
    if (weather_task_handle) return;
    if (!weather_request) weather_request = xSemaphoreCreateBinary();
    if (!weather_done) weather_done = xSemaphoreCreateBinary();
    if (!weather_request || !weather_done) {
        ESP_LOGW(kTag, "Weather worker semaphore allocation failed; using serial fetch");
        return;
    }
    auto *stack = static_cast<StackType_t *>(heap_caps_malloc(8192, MALLOC_CAP_SPIRAM));
    if (!stack) {
        ESP_LOGW(kTag, "Weather worker PSRAM stack allocation failed; using serial fetch");
        return;
    }
    weather_task_handle = xTaskCreateStatic(weather_worker_task, "Weather", 8192, nullptr, 1,
                                            stack, &weather_task_tcb);
    if (!weather_task_handle) {
        std::free(stack);
        ESP_LOGW(kTag, "Weather worker creation failed; using serial fetch");
        return;
    }
    ESP_LOGI(kTag, "Weather worker started with 8 KiB PSRAM stack");
}

bool fetch_panel_data(panel::PanelData &data, FetchCallback callback, void *context,
                      bool force_location, bool weather_only) {
    if (!wifi_connected()) {
        if (weather_only) data.weather_valid = false;
        else panel::clear_network_data(data);
        return false;
    }

    bool changed = false;
    data.weather_valid = false;
    const uint32_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    auto &audio = Application::GetInstance().GetAudioService();
    const bool audio_ready = audio.IsAfeWakeWord() && !audio.IsAudioProcessorRunning();
    const bool parallel_weather = !weather_only && parallel_fetch_available(
        free_internal, weather_task_handle != nullptr && audio_ready);
    if (parallel_weather) {
        weather_json = nullptr;
        weather_force_location = force_location;
        xSemaphoreGive(weather_request);
    }
    ESP_LOGI(kTag, "Fetch mode: %s (free internal=%u bytes)",
             parallel_weather ? "parallel" : "serial", static_cast<unsigned>(free_internal));
    auto fetch_json = [&](FetchRegion region, const char *label, const char *url, const char *key) {
        char *json = request_json_alloc(label, url, key);
        FetchMessage message = {region, json, json != nullptr};
        changed = apply_result(data, message, callback, context) || changed;
    };

    if (!weather_only) {
        data.gold_valid = false;
        data.breadth_valid = false;
        for (int i = 0; i < 3; ++i) data.indices_valid[i] = false;
        for (int i = 0; i < 2; ++i) {
            data.kimi[i].interval.valid = false;
            data.kimi[i].weekly.valid = false;
        }

        // Only this task and the persistent weather worker perform panel HTTPS,
        // so a parallel cycle has at most two active connections.
        fetch_json(FetchRegion::kMarket, "Market", MARKET_API_URL, "");
        fetch_json(FetchRegion::kBreadth, "Breadth", MARKET_BREADTH_API_URL, "");

        if (force_location || refresh_due(last_sntp_us, esp_timer_get_time(), kSntpIntervalUs)) {
            if (sync_time(15000)) {
                last_sntp_us = esp_timer_get_time();
                ESP_LOGI(kTag, "SNTP synchronized; next automatic refresh after 30 minutes");
                if (callback) callback(FetchRegion::kTime, context);
            } else {
                ESP_LOGW(kTag, "SNTP synchronization failed; retrying at the next network cycle");
            }
        }

        const char *kimi_keys[] = {KIMI_API_KEY_01, KIMI_API_KEY_02};
        for (int i = 0; i < 2; ++i) {
            if (std::strlen(kimi_keys[i]) > 0) {
                fetch_json(i == 0 ? FetchRegion::kKimi01 : FetchRegion::kKimi02,
                           i == 0 ? "Kimi 01" : "Kimi 02", KIMI_USAGE_API_URL, kimi_keys[i]);
            } else if (callback) {
                callback(i == 0 ? FetchRegion::kKimi01 : FetchRegion::kKimi02, context);
            }
        }
    }

    if (parallel_weather) xSemaphoreTake(weather_done, portMAX_DELAY);
    char *weather_response = parallel_weather ? weather_json : request_weather_json(force_location);
    weather_json = nullptr;
    FetchMessage weather = {FetchRegion::kWeather, weather_response, weather_response != nullptr};
    changed = apply_result(data, weather, callback, context) || changed;

    if (!weather_only && std::strlen(PANEL_DATA_URL) > 0)
        fetch_json(FetchRegion::kAll, "Panel", PANEL_DATA_URL, PANEL_DATA_TOKEN);
    return changed;
}

}  // namespace panel_network
