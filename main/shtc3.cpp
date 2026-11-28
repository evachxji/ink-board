#include "shtc3.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "shtc3_utils.h"

namespace {
const char *kTag = "shtc3";
const uint16_t kWake = 0x3517;
const uint16_t kSleep = 0xb098;
const uint16_t kSoftReset = 0x805d;
const uint16_t kReadId = 0xefc8;
const uint16_t kMeasure = 0x7866;  // Normal power, temperature first, no clock stretching.
}

bool Shtc3::command(uint16_t value) {
    if (!device_) return false;
    const uint8_t bytes[] = {static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
    i2c_master_bus_wait_all_done(bus_, pdMS_TO_TICKS(100));
    return i2c_master_transmit(device_, bytes, sizeof(bytes), pdMS_TO_TICKS(200)) == ESP_OK;
}

bool Shtc3::read_id(uint16_t &id) {
    const uint8_t command_bytes[] = {static_cast<uint8_t>(kReadId >> 8), static_cast<uint8_t>(kReadId)};
    uint8_t bytes[3] = {};
    if (i2c_master_transmit_receive(device_, command_bytes, sizeof(command_bytes),
                                    bytes, sizeof(bytes), pdMS_TO_TICKS(200)) != ESP_OK) return false;
    if (panel::shtc3_crc(bytes, 2) != bytes[2]) return false;
    id = (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
    return true;
}

bool Shtc3::init(i2c_master_bus_handle_t shared_bus) {
    bus_ = shared_bus;
    if (!bus_) {
        i2c_master_bus_config_t bus_config = {};
        bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
        bus_config.i2c_port = I2C_NUM_0;
        bus_config.scl_io_num = GPIO_NUM_14;
        bus_config.sda_io_num = GPIO_NUM_13;
        bus_config.glitch_ignore_cnt = 7;
        bus_config.flags.enable_internal_pullup = true;
        if (i2c_new_master_bus(&bus_config, &bus_) != ESP_OK) return false;
    }

    i2c_device_config_t device_config = {};
    device_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device_config.device_address = 0x70;
    device_config.scl_speed_hz = 400000;
    if (i2c_master_bus_add_device(bus_, &device_config, &device_) != ESP_OK) return false;
    if (!command(kWake)) return false;
    vTaskDelay(pdMS_TO_TICKS(50));
    if (!command(kSoftReset)) return false;
    vTaskDelay(pdMS_TO_TICKS(20));
    uint16_t id = 0;
    if (read_id(id)) ESP_LOGI(kTag, "Sensor ID: 0x%04x", id);
    else ESP_LOGW(kTag, "Sensor ID read failed");
    ready_ = true;
    return true;
}

bool Shtc3::read(float &temperature, float &humidity) {
    if (!ready_ || !command(kWake)) return false;
    vTaskDelay(pdMS_TO_TICKS(50));
    bool ok = command(kMeasure);
    if (ok) {
        vTaskDelay(pdMS_TO_TICKS(20));
        uint8_t bytes[6] = {};
        ok = i2c_master_receive(device_, bytes, sizeof(bytes), pdMS_TO_TICKS(200)) == ESP_OK;
        if (ok) ok = panel::shtc3_decode(bytes, temperature, humidity);
    }
    command(kSleep);
    return ok;
}

