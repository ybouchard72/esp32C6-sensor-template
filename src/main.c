#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_ota_ops.h"
#include "nvs_flash.h"

#include "boot_manager/boot_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "wifi_manager/wifi_manager.h"
#include "config_manager/config_manager.h"
#include "ota_manager/ota_manager.h"
#include "battery_monitor/battery_monitor.h"
#include "influx_client/influx_client.h"

#define TAG "main"

void app_main(void)
{
    // Confirm OTA validity early — prevents rollback on next deep-sleep restart.
    // Safe to call even when no OTA update is pending.
    esp_ota_mark_app_valid_cancel_rollback();

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    boot_manager_init();

    if (boot_manager_get_reason() == BOOT_REASON_FACTORY_RESET) {
        ESP_LOGW(TAG, "Factory reset: effacement NVS");
        nvs_mgr_erase_all();
    }

    // --- Batterie ---
    battery_monitor_init();
    int  batt_pct = battery_monitor_get_percent();
    bool batt_low = battery_monitor_is_low();
    ESP_LOGI(TAG, "Batterie: %d%%%s", batt_pct, batt_low ? " (faible)" : "");

    // --- WiFi ---
    wifi_manager_init();
    wifi_mgr_result_t wifi_res = wifi_manager_connect(10000);

    if (wifi_res != WIFI_MGR_OK) {
        boot_manager_on_wifi_fail();
        uint32_t fails    = boot_manager_get_wifi_fail_count();
        uint32_t penalty  = (fails > 3) ? 3 : fails + 1;
        uint32_t interval = NVS_DEFAULT_SLEEP_S * penalty;
        ESP_LOGW(TAG, "WiFi échoué - sleep %lus (x%u)", (unsigned long)interval, penalty);
        esp_sleep_enable_timer_wakeup((uint64_t)interval * 1000000ULL);
        esp_deep_sleep_start();
    }

    boot_manager_on_wifi_success();

    // --- Config distante ---
    config_manager_fetch();

    // --- OTA (peut redémarrer ici si mise à jour disponible) ---
    ota_manager_check();

    // --- Capteur (projet-spécifique) ---
    // TODO: remplacer par la lecture réelle du capteur
    // sensor_data_t data;
    // sensor_read(&data);

    // --- InfluxDB ---
    // TODO: construire la ligne avec les données réelles du capteur
    char line[128];
    char device[32] = "template";
    nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_DEVICE_NAME, device, sizeof(device));
    snprintf(line, sizeof(line), "system,device=%s battery_pct=%d", device, batt_pct);
    influx_client_post_line(line);

    wifi_manager_disconnect();

    // --- Deep sleep ---
    uint32_t sleep_s = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_SLEEP_INTERVAL, NVS_DEFAULT_SLEEP_S);
    uint32_t mul     = batt_low
        ? nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_BATT_LOW_MUL, NVS_DEFAULT_BATT_MUL)
        : 1;

    ESP_LOGI(TAG, "Deep sleep %lus (x%u)...", (unsigned long)sleep_s, mul);
    esp_sleep_enable_timer_wakeup((uint64_t)sleep_s * mul * 1000000ULL);
    esp_deep_sleep_start();
}
