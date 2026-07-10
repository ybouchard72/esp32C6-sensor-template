#include "config_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "json_utils/json_utils.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <string.h>
#include <stdlib.h>

#define TAG      "cfg"
#define JSON_CAP 4096

typedef struct { char *buf; int len; int cap; } http_ctx_t;

static char s_json[JSON_CAP];
static bool s_loaded = false;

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

static const char *load_json(void)
{
    if (!s_loaded) {
        nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_CFG_JSON, s_json, sizeof(s_json));
        s_loaded = true;
    }
    return s_json;
}

bool config_get_str(const char *key, char *out, size_t sz)
{
    return json_get_str(load_json(), key, out, sz);
}

int32_t config_get_int(const char *key, int32_t default_val)
{
    int32_t v;
    if (json_get_int(load_json(), key, &v)) return v;
    return default_val;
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

    char *buf = calloc(1, JSON_CAP);
    if (!buf) return CONFIG_MGR_HTTP_FAIL;

    http_ctx_t ctx = { .buf = buf, .len = 0, .cap = JSON_CAP };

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

    int32_t new_ver = 0;
    if (json_get_int(buf, "cfg_version", &new_ver)) {
        uint32_t stored = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_CFG_VERSION, 0);
        if ((uint32_t)new_ver == stored) {
            ESP_LOGI(TAG, "Config v%u déjà à jour", stored);
            free(buf);
            return CONFIG_MGR_NO_CHANGE;
        }
        nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_CFG_VERSION, (uint32_t)new_ver);
    }

    nvs_mgr_set_str(NVS_NS_CFG, NVS_KEY_CFG_JSON, buf);
    strncpy(s_json, buf, JSON_CAP - 1);
    s_json[JSON_CAP - 1] = '\0';
    s_loaded = true;

    free(buf);
    ESP_LOGI(TAG, "Config mise à jour (v%d)", (int)new_ver);
    return CONFIG_MGR_OK;
}
