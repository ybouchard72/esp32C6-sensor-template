#include "led_indicator.h"
#include "led_strip.h"
#include "led_strip_rmt.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <stdbool.h>

#define NEOPIXEL_GPIO        9
#define NEOPIXEL_POWER_GPIO  20
#define BRIGHTNESS           8    // ~3% max — visible indoors, ~1.5mA
#define BLINK_SLOW_MS        800  // BLE advertising, WiFi timeout
#define BLINK_FAST_MS        250  // OTA, erreur critique

static led_strip_handle_t   s_strip    = NULL;
static volatile led_state_t s_state    = LED_OFF;
static volatile bool        s_silent   = false;
static TaskHandle_t         s_task     = NULL;
static const char          *TAG        = "led";

static void set_color(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_strip) return;
    if (r == 0 && g == 0 && b == 0) {
        led_strip_clear(s_strip);
    } else {
        led_strip_set_pixel(s_strip, 0, r, g, b);
        led_strip_refresh(s_strip);
    }
}

static void blink_task(void *arg)
{
    bool on = false;
    while (1) {
        led_state_t st = s_state;
        TickType_t  period;

        switch (st) {
            // --- Alertes toujours visibles ---
            case LED_BOOT:
                set_color(BRIGHTNESS, BRIGHTNESS, BRIGHTNESS); // Blanc
                period = portMAX_DELAY;
                break;
            case LED_PROV_WAIT:
                set_color(0, 0, on ? BRIGHTNESS : 0);          // Bleu lent
                on = !on;
                period = pdMS_TO_TICKS(BLINK_SLOW_MS);
                break;
            case LED_PROV_ACTIVE:
                set_color(0, 0, BRIGHTNESS);                   // Bleu fixe
                period = portMAX_DELAY;
                break;
            case LED_WIFI_TIMEOUT:
                set_color(on ? BRIGHTNESS : 0, 0, 0);          // Rouge lent
                on = !on;
                period = pdMS_TO_TICKS(BLINK_SLOW_MS);
                break;
            case LED_OTA:
                set_color(on ? BRIGHTNESS : 0, 0, on ? BRIGHTNESS : 0); // Magenta rapide
                on = !on;
                period = pdMS_TO_TICKS(BLINK_FAST_MS);
                break;
            case LED_ERROR:
                set_color(BRIGHTNESS, 0, 0);                   // Rouge fixe
                period = portMAX_DELAY;
                break;
            case LED_ERROR_BLINK:
                set_color(on ? BRIGHTNESS : 0, 0, 0);          // Rouge rapide
                on = !on;
                period = pdMS_TO_TICKS(BLINK_FAST_MS);
                break;
            case LED_CONFIG_ERROR:
                set_color(0, on ? BRIGHTNESS : 0, on ? BRIGHTNESS : 0); // Cyan lent
                on = !on;
                period = pdMS_TO_TICKS(BLINK_SLOW_MS);
                break;
            case LED_OTA_ERROR:
                set_color(on ? BRIGHTNESS : 0, on ? (BRIGHTNESS / 3) : 0, 0); // Orange rapide
                on = !on;
                period = pdMS_TO_TICKS(BLINK_FAST_MS);
                break;

            // --- Indicateurs de progression (supprimés en mode silencieux) ---
            case LED_WIFI_CONNECTING:
                set_color(on ? BRIGHTNESS : 0, on ? BRIGHTNESS : 0, 0); // Jaune rapide
                on = !on;
                period = pdMS_TO_TICKS(BLINK_FAST_MS);
                break;
            case LED_WIFI_OK:
                set_color(0, BRIGHTNESS, 0);                   // Vert fixe
                period = portMAX_DELAY;
                break;
            case LED_OFF:
            default:
                set_color(0, 0, 0);
                period = portMAX_DELAY;
                break;
        }

        uint32_t notified = ulTaskNotifyTake(pdTRUE, period);
        if (notified) on = false;
    }
}

void led_indicator_init(void)
{
    gpio_config_t pwr = {
        .pin_bit_mask = (1ULL << NEOPIXEL_POWER_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
    };
    gpio_config(&pwr);
    gpio_set_level(NEOPIXEL_POWER_GPIO, 1);

    led_strip_config_t cfg = {
        .strip_gpio_num         = NEOPIXEL_GPIO,
        .max_leds               = 1,
        .led_model              = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    };
    led_strip_rmt_config_t rmt = {
        .resolution_hz = 10 * 1000 * 1000,
    };
    esp_err_t err = led_strip_new_rmt_device(&cfg, &rmt, &s_strip);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NeoPixel init échoué: %s", esp_err_to_name(err));
        s_strip = NULL;
    } else {
        led_strip_clear(s_strip);
    }

    xTaskCreate(blink_task, "led_blink", 2048, NULL, 5, &s_task);
}

void led_indicator_silence(bool silent)
{
    s_silent = silent;
}

void led_indicator_set(led_state_t state)
{
    // En mode silencieux, ignorer les états de progression
    if (s_silent) {
        switch (state) {
            case LED_WIFI_CONNECTING:
            case LED_WIFI_OK:
                return;
            default:
                break;
        }
    }
    s_state = state;
    if (s_task) xTaskNotifyGive(s_task);
}
