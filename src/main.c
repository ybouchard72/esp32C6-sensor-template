#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "led_indicator/led_indicator.h"
#include "wifi_manager/wifi_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "config_manager/config_manager.h"
#include "ota_manager/ota_manager.h"
#include "sleep_manager/sleep_manager.h"

#define TAG              "main"
#define RED_LED_GPIO     15
#define NVS_KEY_RST_CNT  "rst_count"
#define NVS_KEY_PEND_RST "pending_rst"

static void red_blink(int n)
{
    gpio_set_direction(RED_LED_GPIO, GPIO_MODE_OUTPUT);
    for (int i = 0; i < n; i++) {
        gpio_set_level(RED_LED_GPIO, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
        gpio_set_level(RED_LED_GPIO, 0);
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

void app_main(void)
{
    nvs_flash_init();

    esp_reset_reason_t reason  = esp_reset_reason();
    uint32_t           pending = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_PEND_RST, 0);

    // -------------------------------------------------------
    // État "factory reset en attente de confirmation"
    // -------------------------------------------------------
    if (pending) {
        if (reason == ESP_RST_SW) {
            // Notre propre redémarrage après 3×RST — countdown 15s
            // Un seul RST pendant ce temps annule tout
            ESP_LOGW(TAG, "Factory reset en attente — pressez RST pour annuler (15s)");
            gpio_set_direction(RED_LED_GPIO, GPIO_MODE_OUTPUT);
            for (int i = 0; i < 30; i++) {           // 30 × 500ms = 15s
                gpio_set_level(RED_LED_GPIO, i % 2);  // Blink 1Hz
                vTaskDelay(pdMS_TO_TICKS(500));
            }
            gpio_set_level(RED_LED_GPIO, 0);
            // Expiré sans intervention → factory reset confirmé
            ESP_LOGW(TAG, "Confirmé — NVS effacé");
            nvs_mgr_erase_all();
            esp_restart();
        } else if (reason == ESP_RST_EXT) {
            // Utilisateur a pressé RST → annulation
            ESP_LOGI(TAG, "Factory reset annulé");
            nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_PEND_RST, 0);
            nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_RST_CNT,  0);
            // Fall-through → boot normal, credentials intacts
        } else {
            // Power-on, watchdog, brownout → annulation par sécurité
            ESP_LOGI(TAG, "Factory reset annulé (power cycle / WDT)");
            nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_PEND_RST, 0);
            nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_RST_CNT,  0);
        }
    }

    // -------------------------------------------------------
    // Détection 3×RST
    // -------------------------------------------------------
    uint32_t rst_count = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_RST_CNT, 0) + 1;
    nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_RST_CNT, rst_count);

    if (rst_count == 2) {
        red_blink(2);  // Indice : "encore un RST pour factory reset"
    } else if (rst_count >= 3) {
        ESP_LOGW(TAG, "3×RST — déclenchement factory reset");
        red_blink(5);  // 5 flashs rapides : "compris, compte à rebours démarre"
        nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_PEND_RST, 1);
        nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_RST_CNT,  0);
        esp_restart();
    }

    // -------------------------------------------------------
    // Boot normal
    // -------------------------------------------------------
    led_indicator_init();

    bool normal_wakeup = (esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER)) != 0;

    if (normal_wakeup) {
        ESP_LOGI(TAG, "Wakeup timer — mode silencieux");
        led_indicator_silence(true);
    } else {
        ESP_LOGI(TAG, "Premier boot / reset manuel");
        led_indicator_set(LED_BOOT);
        vTaskDelay(pdMS_TO_TICKS(300));
        led_indicator_set(LED_OFF);
    }

    wifi_manager_init();
    wifi_mgr_result_t result = wifi_manager_connect(10000);

    // Boot stable — remet le compteur à zéro avant toute opération réseau
    // (évite que des crashs OTA/config déclenchent un factory reset)
    nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_RST_CNT, 0);

    if (result == WIFI_MGR_OK) {
        ESP_LOGI(TAG, "WiFi connecté");
        led_indicator_set(LED_WIFI_OK);

        // 1. Confirmer que ce firmware fonctionne (annule rollback OTA)
        ota_manager_mark_valid();

        // 2. Mettre à jour la config distante si une nouvelle version est disponible
        config_mgr_result_t cfg_result = config_manager_fetch();
        if (cfg_result != CONFIG_MGR_OK && cfg_result != CONFIG_MGR_NO_CHANGE) {
            ESP_LOGW(TAG, "Config inaccessible (code %d)", cfg_result);
            led_indicator_set(LED_CONFIG_ERROR);
            vTaskDelay(pdMS_TO_TICKS(3000));
        }

        // 3. Vérifier et télécharger le firmware (reboot si mise à jour)
        ota_mgr_result_t ota_result = ota_manager_check();
        if (ota_result == OTA_MGR_FAILED) {
            ESP_LOGW(TAG, "OTA échoué");
            led_indicator_set(LED_OTA_ERROR);
            vTaskDelay(pdMS_TO_TICKS(3000));
        }

    } else if (result == WIFI_MGR_TIMEOUT) {
        ESP_LOGW(TAG, "WiFi timeout");
        led_indicator_set(LED_WIFI_TIMEOUT);
    } else {
        ESP_LOGE(TAG, "WiFi échoué");
        led_indicator_set(LED_ERROR);
    }

    // TODO: battery_monitor_init() + sensor_read() + influx_client_post_line()

    sleep_manager_enter();  // ne retourne jamais
}
