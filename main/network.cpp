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
#include "provider_json.h"
#include "panel_utils.h"
#include "refresh_schedule.h"
#include "trading_schedule.h"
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
    const int64_t started_us = esp_timer_get_time();
    esp_err_t result = ESP_FAIL;
    int status = -1;
    for (int attempt = 1; ; ++attempt) {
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
        esp_http_client_set_header(client, "Accept", "application/json");
        if (std::strcmp(label, "Market") == 0)
            esp_http_client_set_header(client, "Referer", "https://finance.sina.com.cn/");
        if (key && std::strlen(key) > 0) {
            char authorization[384];
            const int written = std::snprintf(authorization, sizeof(authorization), "Bearer %s", key);
            if (written > 0 && static_cast<size_t>(written) < sizeof(authorization))
                esp_http_client_set_header(client, "Authorization", authorization);
            else
                ESP_LOGW(kTag, "%s key too long; request will be unauthenticated", label);
        }
        result = esp_http_client_perform(client);
        status = esp_http_client_get_status_code(client);
        esp_http_client_cleanup(client);
        if (!http_fetch_header_retry_due(static_cast<int>(result), attempt)) break;
        ESP_LOGW(kTag, "%s response header read failed; retrying (%d/%d)",
                 label, attempt + 1, kHttpFetchHeaderMaxAttempts);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    if (error_out) *error_out = result;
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
int64_t last_trading_calendar_us = 0;
panel::TradingCalendar trading_calendar;
double cached_latitude = 0;
double cached_longitude = 0;
bool location_valid = false;

SemaphoreHandle_t weather_request = nullptr;
SemaphoreHandle_t weather_done = nullptr;
TaskHandle_t weather_task_handle = nullptr;
StaticTask_t weather_task_tcb;
bool weather_force_location = false;
char *weather_json = nullptr;

SemaphoreHandle_t aux_request = nullptr;
SemaphoreHandle_t aux_done = nullptr;
TaskHandle_t aux_task_handle = nullptr;
StaticTask_t aux_task_tcb;
int aux_calendar_year = 0;
char *aux_json = nullptr;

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

int trading_calendar_request_year(bool force_all) {
    const std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_r(&now, &local);
    const int year = local.tm_year + 1900;
    if (year < 2024) {
        ESP_LOGW(kTag, "Trading calendar skipped: local time is not valid");
        return -1;
    }
    if (!force_all && !panel::trading_calendar_refresh_due(
            last_trading_calendar_us, esp_timer_get_time(), trading_calendar, year)) return 0;
    return year;
}

char *request_trading_calendar_json(int year) {
    char url[160];
    std::snprintf(url, sizeof(url), "https://timor.tech/api/holiday/year/%d", year);
    return request_json_alloc("TradingCalendar", url);
}

bool apply_trading_calendar_json(char *json, int year) {
    panel::TradingCalendar updated;
    const bool ok = json && panel::parse_trading_calendar_json(json, year, updated);
    if (ok) {
        trading_calendar = updated;
        last_trading_calendar_us = esp_timer_get_time();
        ESP_LOGI(kTag, "Trading calendar updated: year=%d; next automatic refresh after 30 days", year);
    } else {
        // 失败后下个 5 分钟周期重试；无当年缓存时 is_trading_session 退化为普通工作日。
        ESP_LOGW(kTag, "Trading calendar refresh failed; using cached year or weekday fallback");
    }
    std::free(json);
    return ok;
}

bool trading_session_now() {
    const std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_r(&now, &local);
    return panel::is_trading_session(local, trading_calendar);
}

void weather_worker_task(void *) {
    for (;;) {
        xSemaphoreTake(weather_request, portMAX_DELAY);
        weather_json = request_weather_json(weather_force_location);
        xSemaphoreGive(weather_done);
    }
}

void aux_worker_task(void *) {
    for (;;) {
        xSemaphoreTake(aux_request, portMAX_DELAY);
        if (aux_calendar_year > 0) {
            aux_json = request_trading_calendar_json(aux_calendar_year);
        } else {
            aux_json = request_json_alloc("Kimi 02", KIMI_USAGE_API_URL, KIMI_API_KEY_02);
        }
        xSemaphoreGive(aux_done);
    }
}

void start_aux_calendar(int year) {
    aux_calendar_year = year;
    aux_json = nullptr;
    xSemaphoreGive(aux_request);
}

void start_aux_kimi02() {
    aux_calendar_year = 0;
    aux_json = nullptr;
    xSemaphoreGive(aux_request);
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

    if (!aux_request) aux_request = xSemaphoreCreateBinary();
    if (!aux_done) aux_done = xSemaphoreCreateBinary();
    if (!aux_request || !aux_done) {
        ESP_LOGW(kTag, "Auxiliary worker semaphore allocation failed; using dual/serial fetch");
        return;
    }
    auto *aux_stack = static_cast<StackType_t *>(heap_caps_malloc(8192, MALLOC_CAP_SPIRAM));
    if (!aux_stack) {
        ESP_LOGW(kTag, "Auxiliary worker PSRAM stack allocation failed; using dual/serial fetch");
        return;
    }
    aux_task_handle = xTaskCreateStatic(aux_worker_task, "FetchAux", 8192, nullptr, 1,
                                        aux_stack, &aux_task_tcb);
    if (!aux_task_handle) {
        std::free(aux_stack);
        ESP_LOGW(kTag, "Auxiliary worker creation failed; using dual/serial fetch");
        return;
    }
    ESP_LOGI(kTag, "Auxiliary fetch worker started with 8 KiB PSRAM stack");
}

bool fetch_panel_data(panel::PanelData &data, FetchCallback callback, void *context,
                      bool force_all, bool weather_only) {
    if (!wifi_connected()) return false;

    bool changed = false;
    const bool market_due = !weather_only && (force_all || trading_session_now());
    const uint32_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t minimum_internal = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    auto &audio = Application::GetInstance().GetAudioService();
    const bool audio_ready = audio.IsAfeWakeWord() && !audio.IsAudioProcessorRunning();
    const bool parallel_weather = !weather_only && !market_due && parallel_fetch_available(
        free_internal, weather_task_handle != nullptr && audio_ready);
    const bool parallel_aux = !weather_only && !market_due && third_fetch_available(
        free_internal, minimum_internal, aux_task_handle != nullptr, audio_ready);
    if (parallel_weather) {
        weather_json = nullptr;
        weather_force_location = force_all;
        xSemaphoreGive(weather_request);
    }
    ESP_LOGI(kTag, "Fetch lanes (max): %u (free internal=%u, minimum=%u bytes)",
             1U + (parallel_weather ? 1U : 0U) + (parallel_aux ? 1U : 0U),
             static_cast<unsigned>(free_internal), static_cast<unsigned>(minimum_internal));
    auto fetch_json = [&](FetchRegion region, const char *label, const char *url, const char *key) {
        char *json = request_json_alloc(label, url, key);
        FetchMessage message = {region, json, json != nullptr};
        changed = apply_result(data, message, callback, context) || changed;
    };

    if (!weather_only) {
        const int calendar_year = trading_calendar_request_year(force_all);
        bool aux_calendar = parallel_aux && calendar_year > 0;
        if (aux_calendar) {
            start_aux_calendar(calendar_year);
        } else if (calendar_year > 0) {
            apply_trading_calendar_json(request_trading_calendar_json(calendar_year), calendar_year);
        }

        if (!market_due)
            ESP_LOGD(kTag, "Market refresh skipped outside the trading session");

        const bool have_kimi02 = std::strlen(KIMI_API_KEY_02) > 0;
        bool aux_kimi02 = parallel_aux && !aux_calendar && have_kimi02;
        if (aux_kimi02) start_aux_kimi02();

        // SNTP 与辅助链路的日历/Kimi 请求重叠执行，不占额外 TLS 连接。
        if (force_all || refresh_due(last_sntp_us, esp_timer_get_time(), kSntpIntervalUs)) {
            if (sync_time(15000)) {
                last_sntp_us = esp_timer_get_time();
                ESP_LOGI(kTag, "SNTP synchronized; next automatic refresh after 30 minutes");
                if (callback) callback(FetchRegion::kTime, context);
            } else {
                ESP_LOGW(kTag, "SNTP synchronization failed; retrying at the next network cycle");
            }
        }

        if (market_due) {
            fetch_json(FetchRegion::kMarket, "Market", MARKET_API_URL, "");
            fetch_json(FetchRegion::kBreadth, "Breadth", MARKET_BREADTH_API_URL, "");
        }

        if (aux_calendar) {
            xSemaphoreTake(aux_done, portMAX_DELAY);
            char *json = aux_json;
            aux_json = nullptr;
            apply_trading_calendar_json(json, calendar_year);
            aux_calendar = false;
        }
        if (parallel_aux && !aux_kimi02 && have_kimi02) {
            start_aux_kimi02();
            aux_kimi02 = true;
        }

        if (std::strlen(KIMI_API_KEY_01) > 0) {
            fetch_json(FetchRegion::kKimi01, "Kimi 01", KIMI_USAGE_API_URL, KIMI_API_KEY_01);
        } else if (callback) {
            callback(FetchRegion::kKimi01, context);
        }
        if (aux_kimi02) {
            xSemaphoreTake(aux_done, portMAX_DELAY);
            FetchMessage message = {FetchRegion::kKimi02, aux_json, aux_json != nullptr};
            aux_json = nullptr;
            changed = apply_result(data, message, callback, context) || changed;
        } else if (have_kimi02) {
            fetch_json(FetchRegion::kKimi02, "Kimi 02", KIMI_USAGE_API_URL, KIMI_API_KEY_02);
        } else if (callback) {
            callback(FetchRegion::kKimi02, context);
        }
    }

    if (parallel_weather) xSemaphoreTake(weather_done, portMAX_DELAY);
    char *weather_response = parallel_weather ? weather_json : request_weather_json(force_all);
    weather_json = nullptr;
    FetchMessage weather = {FetchRegion::kWeather, weather_response, weather_response != nullptr};
    changed = apply_result(data, weather, callback, context) || changed;

    return changed;
}

}  // namespace panel_network
