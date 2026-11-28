#include "network.h"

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
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "config.h"
#include "panel_config.h"
#include "panel_json.h"
#include "provider_json.h"
#include "panel_utils.h"
#include "refresh_schedule.h"

namespace panel_network {
namespace {
const char *kTag = "network";
const int kConnectedBit = BIT0;
EventGroupHandle_t events = nullptr;
SemaphoreHandle_t http_slots = nullptr;
bool netif_ready = false;
bool wifi_started = false;
bool sntp_started = false;
int retry_count = 0;

void event_handler(void *, esp_event_base_t base, int32_t id, void *event_data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (events) xEventGroupClearBits(events, kConnectedBit);
        const auto *disconnected = static_cast<wifi_event_sta_disconnected_t *>(event_data);
        ++retry_count;
        ESP_LOGW(kTag, "Wi-Fi disconnected (reason=%d); reconnecting attempt %d",
                 disconnected ? disconnected->reason : -1, retry_count);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retry_count = 0;
        if (events) xEventGroupSetBits(events, kConnectedBit);
        ESP_LOGI(kTag, "Wi-Fi connected and IP address obtained");
    }
}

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

bool wifi_configured() { return std::strlen(WIFI_SSID) > 0; }

void start_wifi() {
    if (wifi_started || !wifi_configured()) return;
    if (!events) events = xEventGroupCreate();
    if (!http_slots) http_slots = xSemaphoreCreateCounting(3, 3);
    if (!netif_ready) {
        ESP_ERROR_CHECK(esp_netif_init());
        ESP_ERROR_CHECK(esp_event_loop_create_default());
        esp_netif_create_default_wifi_sta();
        wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
        ESP_ERROR_CHECK(esp_wifi_init(&config));
        ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, nullptr, nullptr));
        ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, nullptr, nullptr));
        netif_ready = true;
    }
    wifi_config_t config = {};
    std::strncpy(reinterpret_cast<char *>(config.sta.ssid), WIFI_SSID, sizeof(config.sta.ssid) - 1);
    std::strncpy(reinterpret_cast<char *>(config.sta.password), WIFI_PASSWORD, sizeof(config.sta.password) - 1);
    config.sta.threshold.authmode = WIFI_AUTH_WPA_PSK;
    config.sta.pmf_cfg.capable = true;
    config.sta.pmf_cfg.required = false;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
    wifi_started = true;
}

bool wait_for_wifi(uint32_t timeout_ms) {
    if (!events) return false;
    const EventBits_t bits = xEventGroupWaitBits(events, kConnectedBit, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
    return (bits & kConnectedBit) != 0;
}

bool wifi_connected() {
    return events && (xEventGroupGetBits(events) & kConnectedBit) != 0;
}

int signal_bars() {
    if (!wifi_connected()) return 0;
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return 0;
    return panel::wifi_bars(ap.rssi);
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
    if (http_slots) xSemaphoreTake(http_slots, portMAX_DELAY);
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
    if (http_slots) xSemaphoreGive(http_slots);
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

struct HttpTaskArgs {
    QueueHandle_t queue;
    const char *label;
    const char *url;
    const char *key;
    FetchRegion region;
};

struct WeatherTaskArgs {
    QueueHandle_t queue;
    bool force_location;
};

int64_t last_sntp_us = 0;
int64_t last_location_us = 0;
double cached_latitude = 0;
double cached_longitude = 0;
bool location_valid = false;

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

void queue_result(QueueHandle_t queue, FetchRegion region, char *json, bool ok) {
    FetchMessage message = {region, json, ok};
    xQueueSend(queue, &message, portMAX_DELAY);
}

void http_task(void *parameter) {
    auto *args = static_cast<HttpTaskArgs *>(parameter);
    char *json = request_json_alloc(args->label, args->url, args->key);
    queue_result(args->queue, args->region, json, json != nullptr);
    vTaskDelete(nullptr);
}

void weather_task(void *parameter) {
    auto *args = static_cast<WeatherTaskArgs *>(parameter);
    const int64_t now_us = esp_timer_get_time();
    bool have_location = location_valid;
    if (args->force_location || refresh_due(last_location_us, now_us, kLocationIntervalUs)) {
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
    queue_result(args->queue, FetchRegion::kWeather, json, json != nullptr);
    vTaskDelete(nullptr);
}

void sntp_task(void *parameter) {
    QueueHandle_t queue = static_cast<QueueHandle_t>(parameter);
    const bool ok = sync_time(15000);
    queue_result(queue, FetchRegion::kTime, nullptr, ok);
    vTaskDelete(nullptr);
}

void start_http_task(HttpTaskArgs &args) {
    if (xTaskCreate(http_task, args.label, 8192, &args, 1, nullptr) != pdPASS) {
        ESP_LOGW(kTag, "%s task creation failed", args.label);
        queue_result(args.queue, args.region, nullptr, false);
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

bool fetch_panel_data(panel::PanelData &data, FetchCallback callback, void *context,
                      bool force_location, bool weather_only) {
    if (!wifi_connected()) {
        if (weather_only) data.weather_valid = false;
        else panel::clear_network_data(data);
        return false;
    }

    QueueHandle_t queue = xQueueCreate(10, sizeof(FetchMessage));
    if (!queue) return false;
    int pending_messages = 0;
    bool changed = false;
    data.weather_valid = false;

    WeatherTaskArgs weather_args = {queue, force_location};
    if (xTaskCreate(weather_task, "Weather", 8192, &weather_args, 1, nullptr) == pdPASS) {
        ++pending_messages;
    } else {
        queue_result(queue, FetchRegion::kWeather, nullptr, false);
        ++pending_messages;
    }

    HttpTaskArgs market_args = {queue, "Market", MARKET_API_URL, "", FetchRegion::kMarket};
    HttpTaskArgs breadth_args = {queue, "Breadth", MARKET_BREADTH_API_URL, "", FetchRegion::kBreadth};
    HttpTaskArgs kimi_args[2] = {
        {queue, "Kimi 01", KIMI_USAGE_API_URL, KIMI_API_KEY_01, FetchRegion::kKimi01},
        {queue, "Kimi 02", KIMI_USAGE_API_URL, KIMI_API_KEY_02, FetchRegion::kKimi02},
    };
    HttpTaskArgs panel_args = {queue, "Panel", PANEL_DATA_URL, PANEL_DATA_TOKEN, FetchRegion::kAll};
    bool sntp_pending = false;
    if (!weather_only) {
        data.gold_valid = false;
        data.breadth_valid = false;
        for (int i = 0; i < 3; ++i) data.indices_valid[i] = false;
        for (int i = 0; i < 2; ++i) {
            data.kimi[i].interval.valid = false;
            data.kimi[i].weekly.valid = false;
        }

        start_http_task(market_args);
        start_http_task(breadth_args);
        pending_messages += 2;
        const char *kimi_keys[] = {KIMI_API_KEY_01, KIMI_API_KEY_02};
        for (int i = 0; i < 2; ++i) {
            if (std::strlen(kimi_keys[i]) > 0) {
                start_http_task(kimi_args[i]);
                ++pending_messages;
            } else if (callback) {
                callback(i == 0 ? FetchRegion::kKimi01 : FetchRegion::kKimi02, context);
            }
        }
        if (std::strlen(PANEL_DATA_URL) > 0) {
            start_http_task(panel_args);
            ++pending_messages;
        }
        if (force_location || refresh_due(last_sntp_us, esp_timer_get_time(), kSntpIntervalUs)) {
            sntp_pending = true;
            if (xTaskCreate(sntp_task, "SNTP", 4096, queue, 1, nullptr) != pdPASS)
                queue_result(queue, FetchRegion::kTime, nullptr, false);
            ++pending_messages;
        }
    }

    FetchMessage pending_kimi[2] = {};
    bool pending_kimi_valid[2] = {false, false};
    FetchMessage pending_panel = {};
    bool has_pending_panel = false;
    auto process_pending_kimi = [&]() {
        for (int i = 0; i < 2; ++i) {
            if (pending_kimi_valid[i]) {
                changed = apply_result(data, pending_kimi[i], callback, context) || changed;
                pending_kimi_valid[i] = false;
            }
        }
    };

    while (pending_messages > 0) {
        FetchMessage message = {};
        xQueueReceive(queue, &message, portMAX_DELAY);
        --pending_messages;
        if (message.region == FetchRegion::kTime) {
            sntp_pending = false;
            if (message.ok) {
                last_sntp_us = esp_timer_get_time();
                ESP_LOGI(kTag, "SNTP synchronized; next automatic refresh after 30 minutes");
                if (callback) callback(FetchRegion::kTime, context);
            } else {
                ESP_LOGW(kTag, "SNTP synchronization failed; retrying at the next network cycle");
            }
            process_pending_kimi();
        } else if ((message.region == FetchRegion::kKimi01 || message.region == FetchRegion::kKimi02) &&
                   sntp_pending) {
            const int account = message.region == FetchRegion::kKimi01 ? 0 : 1;
            pending_kimi[account] = message;
            pending_kimi_valid[account] = true;
        } else if (message.region == FetchRegion::kAll) {
            pending_panel = message;
            has_pending_panel = true;
        } else {
            changed = apply_result(data, message, callback, context) || changed;
        }
    }
    process_pending_kimi();
    if (has_pending_panel) changed = apply_result(data, pending_panel, callback, context) || changed;
    vQueueDelete(queue);
    return changed;
}

}  // namespace panel_network
