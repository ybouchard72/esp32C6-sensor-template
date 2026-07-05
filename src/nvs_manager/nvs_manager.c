#include "nvs_manager.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include <string.h>

#define TAG "nvs"

esp_err_t nvs_mgr_set_str(const char *ns, const char *key, const char *value)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ns, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_str(h, key, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_str [%s/%s] failed: %s", ns, key, esp_err_to_name(err));
    }
    return err;
}

esp_err_t nvs_mgr_get_str(const char *ns, const char *key, char *buf, size_t buf_len)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ns, NVS_READONLY, &h);
    if (err != ESP_OK) {
        buf[0] = '\0';
        return err;
    }

    size_t len = buf_len;
    err = nvs_get_str(h, key, buf, &len);
    nvs_close(h);

    if (err != ESP_OK) {
        buf[0] = '\0';
    }
    return err;
}

esp_err_t nvs_mgr_set_u32(const char *ns, const char *key, uint32_t value)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(ns, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_u32(h, key, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_u32 [%s/%s] failed: %s", ns, key, esp_err_to_name(err));
    }
    return err;
}

uint32_t nvs_mgr_get_u32(const char *ns, const char *key, uint32_t default_val)
{
    nvs_handle_t h;
    if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) {
        return default_val;
    }

    uint32_t value = default_val;
    nvs_get_u32(h, key, &value);
    nvs_close(h);
    return value;
}

bool nvs_mgr_has_key(const char *ns, const char *key)
{
    nvs_handle_t h;
    if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }

    size_t len = 0;
    bool exists = (nvs_get_str(h, key, NULL, &len) == ESP_OK);
    nvs_close(h);
    return exists;
}

bool nvs_mgr_is_provisioned(void)
{
    return nvs_mgr_has_key(NVS_NS_PROV, NVS_KEY_WIFI_SSID) &&
           nvs_mgr_has_key(NVS_NS_PROV, NVS_KEY_CONFIG_URL);
}

esp_err_t nvs_mgr_erase_all(void)
{
    esp_err_t err = nvs_flash_erase();
    if (err == ESP_OK) {
        err = nvs_flash_init();
    }
    ESP_LOGW(TAG, "NVS effacé: %s", esp_err_to_name(err));
    return err;
}
