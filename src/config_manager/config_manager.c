#include "config_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "json_utils/json_utils.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <string.h>
#include <stdlib.h>

#define TAG "cfg"
#define RESPONSE_CAP 4096

typedef struct { char *buf; int len; int cap; } http_ctx_t;

static esp_err_t on_data(esp_http_client_event_t *evt)
{
    http_ctx_t *ctx = evt->user_data;
    if (evt->event_id != HTTP_EVENT_ON_DATA || !ctx) return ESP_OK;
    int space = ctx->cap - ctx->len - 1;
    int copy  = (evt->data_len < space) ? evt->data_len : space;
    if (copy > 0) {
        memcpy(ctx->buf + ctx->len, evt->data, copy);
        ctx->len += copy;
        ctx->buf[ctx->len] = '\0';
    }
    return ESP_OK;
}

config_mgr_result_t config_manager_fetch(void)
{
    char url[256]   = {0};
    char token[128] = {0};
    nvs_mgr_get_str(NVS_NS_PROV, NVS_KEY_CONFIG_URL,   url,   sizeof(url));
    nvs_mgr_get_str(NVS_NS_PROV, NVS_KEY_CONFIG_TOKEN, token, sizeof(token));

    if (url[0] == '\0') {
        ESP_LOGW(TAG, "Aucune URL de configuration en NVS");
        return CONFIG_MGR_NO_URL;
    }

    char *buf = calloc(1, RESPONSE_CAP);
    if (!buf) return CONFIG_MGR_HTTP_FAIL;

    http_ctx_t ctx = { .buf = buf, .len = 0, .cap = RESPONSE_CAP };

    char auth[160];
    snprintf(auth, sizeof(auth), "Bearer %s", token);

    esp_http_client_config_t cfg = {
        .url               = url,
        .method            = HTTP_METHOD_GET,
        .timeout_ms        = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler     = on_data,
        .user_data         = &ctx,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_header(client, "Authorization", auth);

    esp_err_t err    = esp_http_client_perform(client);
    int       status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK || status != 200) {
        ESP_LOGE(TAG, "HTTP GET échoué err=%d status=%d", err, status);
        free(buf);
        return CONFIG_MGR_HTTP_FAIL;
    }

    config_mgr_result_t result = CONFIG_MGR_NO_CHANGE;

    // Check cfg_version before writing anything
    int32_t new_ver = 0;
    if (json_get_int(buf, "cfg_version", &new_ver)) {
        uint32_t stored = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_CFG_VERSION, 0);
        if ((uint32_t)new_ver == stored) {
            ESP_LOGI(TAG, "Config v%u déjà à jour", stored);
            free(buf);
            return CONFIG_MGR_NO_CHANGE;
        }
        nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_CFG_VERSION, (uint32_t)new_ver);
        result = CONFIG_MGR_OK;
    }

    // Apply optional fields (silently skip missing ones)
    int32_t  ival;
    char     sval[256];

    if (json_get_int(buf, "sleep_interval",     &ival)) nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_SLEEP_INTERVAL, (uint32_t)ival);
    if (json_get_int(buf, "batt_low_threshold", &ival)) nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_BATT_LOW_THR,   (uint32_t)ival);
    if (json_get_int(buf, "batt_low_multiplier",&ival)) nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_BATT_LOW_MUL,  (uint32_t)ival);

    if (json_get_str(buf, "device_name",  sval, sizeof(sval))) nvs_mgr_set_str(NVS_NS_CFG, NVS_KEY_DEVICE_NAME,   sval);
    if (json_get_str(buf, "influx_url",   sval, sizeof(sval))) nvs_mgr_set_str(NVS_NS_CFG, NVS_KEY_INFLUX_URL,    sval);
    if (json_get_str(buf, "influx_token", sval, sizeof(sval))) nvs_mgr_set_str(NVS_NS_CFG, NVS_KEY_INFLUX_TOKEN,  sval);
    if (json_get_str(buf, "influx_bucket",sval, sizeof(sval))) nvs_mgr_set_str(NVS_NS_CFG, NVS_KEY_INFLUX_BUCKET, sval);

    free(buf);
    ESP_LOGI(TAG, "Config mise à jour (v%d)", (int)new_ver);
    return result;
}
