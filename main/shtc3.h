#pragma once
#include <cstdint>
#include "driver/i2c_master.h"

class Shtc3 {
public:
    bool init(i2c_master_bus_handle_t shared_bus = nullptr);
    bool read(float &temperature, float &humidity);

private:
    bool command(uint16_t value);
    bool read_id(uint16_t &id);

    i2c_master_bus_handle_t bus_ = nullptr;
    i2c_master_dev_handle_t device_ = nullptr;
    bool ready_ = false;
};
