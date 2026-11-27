#include "battery.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

bool Battery::init() {
    adc_oneshot_unit_init_cfg_t unit_config = {};
    unit_config.unit_id = ADC_UNIT_1;
    adc_oneshot_unit_handle_t adc = nullptr;
    if (adc_oneshot_new_unit(&unit_config, &adc) != ESP_OK) return false;
    adc_ = adc;

    adc_oneshot_chan_cfg_t channel_config = {};
    channel_config.bitwidth = ADC_BITWIDTH_12;
    channel_config.atten = ADC_ATTEN_DB_12;
    if (adc_oneshot_config_channel(adc, ADC_CHANNEL_3, &channel_config) != ESP_OK) return false;

    adc_cali_curve_fitting_config_t cali_config = {};
    cali_config.unit_id = ADC_UNIT_1;
    cali_config.atten = ADC_ATTEN_DB_12;
    cali_config.bitwidth = ADC_BITWIDTH_12;
    adc_cali_handle_t calibration = nullptr;
    if (adc_cali_create_scheme_curve_fitting(&cali_config, &calibration) != ESP_OK) return false;
    calibration_ = calibration;
    ready_ = true;
    return true;
}

bool Battery::read_millivolts(int &millivolts) {
    if (!ready_) return false;
    int raw_sum = 0;
    for (int i = 0; i < 8; ++i) {
        int raw = 0;
        if (adc_oneshot_read(static_cast<adc_oneshot_unit_handle_t>(adc_), ADC_CHANNEL_3, &raw) != ESP_OK)
            return false;
        raw_sum += raw;
    }
    int adc_millivolts = 0;
    if (adc_cali_raw_to_voltage(static_cast<adc_cali_handle_t>(calibration_), raw_sum / 8,
                                &adc_millivolts) != ESP_OK) return false;
    millivolts = adc_millivolts * 3;  // Official board voltage divider.
    return true;
}
