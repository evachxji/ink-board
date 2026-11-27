#include "network.h"

#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <cstring>
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "config.h"
#include "panel_config.h"
#include "panel_json.h"
#include "provider_json.h"
#include "panel_utils.h"

namespace panel_network {
namespace {
const char *kTag = "network";
const int kConnectedBit = BIT0;
EventGroupHandle_t events = nullptr;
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
    }
    const TickType_t start = xTaskGetTickCount();
    while (esp_sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
        if (xTaskGetTickCount() - start > pdMS_TO_TICKS(timeout_ms)) return false;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return true;
}

bool request_json(const char *label, const char *url, const char *key, ResponseBuffer &response) {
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

bool fetch_panel_data(panel::PanelData &data, FetchCallback callback, void *context) {
    if (!wifi_connected()) {
        panel::clear_network_data(data);
        return false;
    }
    ResponseBuffer response = {};
    response.capacity = 16384;
    response.data = static_cast<char *>(std::malloc(response.capacity));
    if (!response.data) {
        panel::clear_network_data(data);
        return false;
    }
    bool changed = false;

    data.weather_valid = false;
    double latitude = 0, longitude = 0;
    if (request_json("Location", IP_LOCATION_API_URL, "", response) &&
        panel::parse_ip_location_json(response.data, latitude, longitude)) {
        char weather_url[512];
        const int written = std::snprintf(weather_url, sizeof(weather_url),
            "%s?latitude=%.6f&longitude=%.6f&current=weather_code&timezone=auto",
            WEATHER_API_URL, latitude, longitude);
        if (written > 0 && static_cast<size_t>(written) < sizeof(weather_url) &&
            request_json("Weather", weather_url, "", response))
            changed = panel::parse_weather_api_json(response.data, data) || changed;
    }
    if (!data.weather_valid) changed = true;
    ESP_LOGI(kTag, "Weather refresh: valid=%d, code=%d", data.weather_valid ? 1 : 0,
             data.weather_valid ? data.weather_code : -1);
    if (callback) callback(FetchRegion::kWeather, context);
    if (request_json("Market", MARKET_API_URL, "", response) &&
        panel::parse_market_api_json(response.data, data)) {
        changed = true;
    } else {
        data.gold_valid = false;
        for (int i = 0; i < 3; ++i) data.indices_valid[i] = false;
        changed = true;
    }
    if (callback) callback(FetchRegion::kMarket, context);
    if (request_json("Breadth", MARKET_BREADTH_API_URL, "", response) &&
        panel::parse_breadth_api_json(response.data, data)) {
        changed = true;
    } else {
        data.breadth_valid = false;
        changed = true;
    }
    if (callback) callback(FetchRegion::kBreadth, context);

    const char *kimi_keys[] = {KIMI_API_KEY_01, KIMI_API_KEY_02};
    for (int i = 0; i < 2; ++i) {
        data.kimi[i].interval.valid = false;
        data.kimi[i].weekly.valid = false;
        if (std::strlen(kimi_keys[i]) > 0) {
            const char *label = i == 0 ? "Kimi 01" : "Kimi 02";
            if (request_json(label, KIMI_USAGE_API_URL, kimi_keys[i], response)) {
                const bool parsed = panel::parse_kimi_api_json(response.data, std::time(nullptr), i, data);
                changed = parsed || changed;
                ESP_LOGI(kTag, "%s quota: Slide(valid=%d,remaining=%d,reset=%lus), Week(valid=%d,remaining=%d)",
                         label, data.kimi[i].interval.valid ? 1 : 0, data.kimi[i].interval.percent,
                         static_cast<unsigned long>(data.kimi[i].interval.reset_seconds),
                         data.kimi[i].weekly.valid ? 1 : 0, data.kimi[i].weekly.percent);
            }
        }
        if (callback) callback(i == 0 ? FetchRegion::kKimi01 : FetchRegion::kKimi02, context);
    }

    // Keep support for an optional previously configured aggregate endpoint.
    if (std::strlen(PANEL_DATA_URL) > 0) {
        if (request_json("Panel", PANEL_DATA_URL, PANEL_DATA_TOKEN, response))
            changed = panel::parse_panel_json(response.data, data) || changed;
        if (callback) callback(FetchRegion::kAll, context);
    }

    std::free(response.data);
    return changed;
}

}  // namespace panel_network
