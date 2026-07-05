#include "battery_monitor.h"
#include "nvs_manager/nvs_manager.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "sdkconfig.h"

#define TAG "batt"

// Fallbacks if Kconfig hasn't been applied yet (e.g., fresh build without sdkconfig)
#ifndef CONFIG_SENSOR_BATT_ADC_CHANNEL
#define CONFIG_SENSOR_BATT_ADC_CHANNEL  4    // GPIO4 on Adafruit ESP32-C6 Feather
#endif
#ifndef CONFIG_SENSOR_BATT_DIVIDER_RATIO
#define CONFIG_SENSOR_BATT_DIVIDER_RATIO 200  // 2:1 voltage divider
#endif

#define BATT_CHANNEL    ((adc_channel_t)CONFIG_SENSOR_BATT_ADC_CHANNEL)
#define DIVIDER_X100    CONFIG_SENSOR_BATT_DIVIDER_RATIO

// LiPo discharge curve endpoints in mV
#define LIPO_MIN_MV  3000
#define LIPO_MAX_MV  4200

static adc_oneshot_unit_handle_t s_adc   = NULL;
static adc_cali_handle_t         s_cali  = NULL;
static bool                      s_ready = false;

esp_err_t battery_monitor_init(void)
{
    if (s_ready) return ESP_OK;

    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &s_adc);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ADC init: %s", esp_err_to_name(err));
        return err;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_oneshot_config_channel(s_adc, BATT_CHANNEL, &chan_cfg);
    if (err != ESP_OK) return err;

    // Calibration: ESP32-C6 supports curve fitting only
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cf_cfg = {
        .unit_id  = ADC_UNIT_1,
        .chan     = BATT_CHANNEL,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    adc_cali_create_scheme_curve_fitting(&cf_cfg, &s_cali);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t lf_cfg = {
        .unit_id  = ADC_UNIT_1,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    adc_cali_create_scheme_line_fitting(&lf_cfg, &s_cali);
#endif

    s_ready = true;
    return ESP_OK;
}

float battery_monitor_get_voltage(void)
{
    if (!s_ready) return 0.0f;

    // Average 8 samples to reduce ADC noise
    int sum = 0;
    for (int i = 0; i < 8; i++) {
        int raw = 0;
        adc_oneshot_read(s_adc, BATT_CHANNEL, &raw);
        sum += raw;
    }

    int mv = 0;
    if (s_cali) {
        adc_cali_raw_to_voltage(s_cali, sum / 8, &mv);
    }

    float voltage = (float)mv * DIVIDER_X100 / 100.0f / 1000.0f;
    ESP_LOGI(TAG, "%.2fV (raw=%d adc=%dmV)", voltage, sum / 8, mv);
    return voltage;
}

int battery_monitor_get_percent(void)
{
    int mv = (int)(battery_monitor_get_voltage() * 1000.0f);
    if (mv <= LIPO_MIN_MV) return 0;
    if (mv >= LIPO_MAX_MV) return 100;
    return (mv - LIPO_MIN_MV) * 100 / (LIPO_MAX_MV - LIPO_MIN_MV);
}

bool battery_monitor_is_low(void)
{
    uint32_t thr = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_BATT_LOW_THR, NVS_DEFAULT_BATT_THR);
    return battery_monitor_get_percent() < (int)thr;
}
