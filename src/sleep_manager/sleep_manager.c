#include "sleep_manager.h"
#include "config_manager/config_manager.h"
#include "battery_monitor/battery_monitor.h"
#include "esp_sleep.h"
#include "esp_log.h"

#define TAG "sleep"

void sleep_manager_enter(void)
{
    const app_config_t *cfg = config_get();
    uint32_t interval_s = cfg->sleep_interval;

    if (battery_monitor_is_low()) {
        uint32_t mul = (uint32_t)cfg->batt_low_multiplier;
        interval_s  *= mul;
        ESP_LOGW(TAG, "Batterie faible — intervalle x%u = %us", (unsigned)mul, (unsigned)interval_s);
    } else {
        ESP_LOGI(TAG, "Deep sleep %us", (unsigned)interval_s);
    }

    esp_sleep_enable_timer_wakeup((uint64_t)interval_s * 1000000ULL);
    esp_deep_sleep_start();
}
