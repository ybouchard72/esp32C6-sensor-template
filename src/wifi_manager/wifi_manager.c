#include "wifi_manager.h"
#include "softap_provisioning/softap_provisioning.h"
#include "led_indicator/led_indicator.h"
#include "nvs_manager/nvs_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include <string.h>

#define TAG "wifi"

#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAILED_BIT     BIT1

static EventGroupHandle_t s_event_group;
static bool s_initialized = false;
static bool s_connected   = false;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT) {
        if (id == WIFI_EVENT_STA_START) {
            esp_wifi_connect();
        } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
            s_connected = false;
            xEventGroupSetBits(s_event_group, WIFI_FAILED_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Connecté - IP: " IPSTR, IP2STR(&ev->ip_info.ip));
        s_connected = true;
        xEventGroupSetBits(s_event_group, WIFI_CONNECTED_BIT);
    }
}

esp_err_t wifi_manager_init(void)
{
    if (s_initialized) return ESP_OK;

    s_event_group = xEventGroupCreate();

    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_ap();   // Pour le provisioning SoftAP
    esp_netif_create_default_wifi_sta();  // Pour la connexion normale

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,    wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT,   IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL);

    s_initialized = true;
    return ESP_OK;
}

wifi_mgr_result_t wifi_manager_connect(uint32_t timeout_ms)
{
    if (!nvs_mgr_is_provisioned()) {
        softap_provisioning_start();
    }

    char ssid[64] = {0};
    char pass[64] = {0};
    nvs_mgr_get_str(NVS_NS_PROV, NVS_KEY_WIFI_SSID, ssid, sizeof(ssid));
    nvs_mgr_get_str(NVS_NS_PROV, NVS_KEY_WIFI_PASS, pass, sizeof(pass));

    wifi_config_t wifi_cfg = {0};
    strlcpy((char *)wifi_cfg.sta.ssid,     ssid, sizeof(wifi_cfg.sta.ssid));
    strlcpy((char *)wifi_cfg.sta.password, pass, sizeof(wifi_cfg.sta.password));

    xEventGroupClearBits(s_event_group, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);

    led_indicator_set(LED_WIFI_CONNECTING);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
    esp_wifi_start();

    TickType_t ticks = (timeout_ms == 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    EventBits_t bits = xEventGroupWaitBits(s_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAILED_BIT,
                                           pdFALSE, pdFALSE, ticks);

    if (bits & WIFI_CONNECTED_BIT) return WIFI_MGR_OK;
    if (bits & WIFI_FAILED_BIT)    return WIFI_MGR_FAILED;
    return WIFI_MGR_TIMEOUT;
}

void wifi_manager_disconnect(void)
{
    esp_wifi_disconnect();
    esp_wifi_stop();
    s_connected = false;
}

bool wifi_manager_is_connected(void)
{
    return s_connected;
}
