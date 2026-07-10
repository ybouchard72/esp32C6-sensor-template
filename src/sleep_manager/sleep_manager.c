#include "sleep_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "battery_monitor/battery_monitor.h"
#include "esp_sleep.h"
#include "esp_log.h"

#define TAG "sleep"

void sleep_manager_enter(void)
{
    uint32_t interval_s = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_SLEEP_INTERVAL, NVS_DEFAULT_SLEEP_S);

    if (battery_monitor_is_low()) {
        uint32_t mul = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_BATT_LOW_MUL, NVS_DEFAULT_BATT_MUL);
        interval_s  *= mul;
        ESP_LOGW(TAG, "Batterie faible — intervalle x%u = %us", (unsigned)mul, (unsigned)interval_s);
    } else {
        ESP_LOGI(TAG, "Deep sleep %us", (unsigned)interval_s);
    }

    esp_sleep_enable_timer_wakeup((uint64_t)interval_s * 1000000ULL);
    esp_deep_sleep_start();
}
