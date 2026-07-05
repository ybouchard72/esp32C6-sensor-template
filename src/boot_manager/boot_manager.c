#include "boot_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_sleep.h"
#include "esp_log.h"
#include "driver/gpio.h"

#define TAG "boot"

// GPIO9 = bouton BOOT sur ESP32-C6 (Adafruit Feather C6)
// Changer cette valeur si le board utilisé est différent
#define FACTORY_RESET_GPIO     9
#define FACTORY_RESET_HOLD_MS  3000

// RTC memory: survit au deep sleep, remis à zéro au power cycle
static RTC_DATA_ATTR uint32_t s_boot_count     = 0;
static RTC_DATA_ATTR uint32_t s_wifi_fail_count = 0;
static RTC_DATA_ATTR bool     s_initialized     = false;

static boot_reason_t s_reason = BOOT_REASON_FIRST_BOOT;

static bool check_factory_reset(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask  = (1ULL << FACTORY_RESET_GPIO),
        .mode          = GPIO_MODE_INPUT,
        .pull_up_en    = GPIO_PULLUP_ENABLE,
        .pull_down_en  = GPIO_PULLDOWN_DISABLE,
        .intr_type     = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);

    if (gpio_get_level(FACTORY_RESET_GPIO) != 0) {
        return false;
    }

    ESP_LOGW(TAG, "BOOT button held - maintenir %d ms pour factory reset...",
             FACTORY_RESET_HOLD_MS);
    vTaskDelay(pdMS_TO_TICKS(FACTORY_RESET_HOLD_MS));

    return gpio_get_level(FACTORY_RESET_GPIO) == 0;
}

void boot_manager_init(void)
{
    if (check_factory_reset()) {
        s_reason         = BOOT_REASON_FACTORY_RESET;
        s_boot_count     = 0;
        s_wifi_fail_count = 0;
        s_initialized    = false;
        ESP_LOGW(TAG, "*** FACTORY RESET déclenché ***");
        return;
    }

    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_causes();

    if (cause == ESP_SLEEP_WAKEUP_TIMER || cause == ESP_SLEEP_WAKEUP_EXT0) {
        s_reason = BOOT_REASON_DEEP_SLEEP_WAKE;
        s_boot_count++;
        ESP_LOGI(TAG, "Réveil deep sleep - cycle #%u, WiFi fails: %u",
                 (unsigned)s_boot_count, (unsigned)s_wifi_fail_count);
    } else if (!s_initialized) {
        s_reason         = BOOT_REASON_FIRST_BOOT;
        s_boot_count     = 1;
        s_wifi_fail_count = 0;
        s_initialized    = true;
        ESP_LOGI(TAG, "Premier boot");
    } else {
        s_reason = BOOT_REASON_RESET;
        s_boot_count++;
        ESP_LOGI(TAG, "Reset manuel - cycle #%u", (unsigned)s_boot_count);
    }
}

boot_reason_t boot_manager_get_reason(void)      { return s_reason; }
uint32_t      boot_manager_get_boot_count(void)  { return s_boot_count; }
uint32_t      boot_manager_get_wifi_fail_count(void) { return s_wifi_fail_count; }

void boot_manager_on_wifi_success(void)
{
    s_wifi_fail_count = 0;
}

void boot_manager_on_wifi_fail(void)
{
    s_wifi_fail_count++;
    ESP_LOGW(TAG, "WiFi échec consécutif #%u", (unsigned)s_wifi_fail_count);
}
