#include "ota_manager.h"
#include "nvs_manager/nvs_manager.h"
#include "config_manager/config_manager.h"
#include "json_utils/json_utils.h"
#include "led_indicator/led_indicator.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_system.h"
#include <string.h>
#include <stdlib.h>

#define TAG "ota"
#define GITHUB_BUF_CAP 16384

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

// "v1.2.3" matches "1.2.3" — compare ignoring leading 'v'
static bool version_newer(const char *github_tag, const char *running)
{
    const char *t = (github_tag[0] == 'v') ? github_tag + 1 : github_tag;
    const char *r = (running[0]    == 'v') ? running    + 1 : running;
    return strcmp(t, r) != 0;
}

// Queries GitHub releases/latest; writes firmware.bin URL into fw_url.
// Sets fw_url[0]='\0' if already up-to-date. Returns ESP_OK on success.
static esp_err_t resolve_firmware_url(const char *api_url, char *fw_url, size_t fw_url_sz, bool force)
{
    char *buf = calloc(1, GITHUB_BUF_CAP);
    if (!buf) return ESP_ERR_NO_MEM;

    http_ctx_t ctx = { .buf = buf, .len = 0, .cap = GITHUB_BUF_CAP };

    esp_http_client_config_t cfg = {
        .url               = api_url,
        .method            = HTTP_METHOD_GET,
        .timeout_ms        = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler     = on_data,
        .user_data         = &ctx,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_header(client, "User-Agent", "ESP32-SensorTemplate/1.0");
    esp_http_client_set_header(client, "Accept",     "application/vnd.github.v3+json");

    esp_err_t err    = esp_http_client_perform(client);
    int       status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK || status != 200) {
        ESP_LOGE(TAG, "GitHub API err=%d status=%d", err, status);
        free(buf);
        return ESP_FAIL;
    }

    char tag[32] = {0};
    if (!json_get_str(buf, "tag_name", tag, sizeof(tag))) {
        ESP_LOGE(TAG, "tag_name introuvable dans la réponse GitHub");
        free(buf);
        return ESP_FAIL;
    }

    const char *running = esp_app_get_description()->version;
    if (!force && !version_newer(tag, running)) {
        ESP_LOGI(TAG, "Firmware à jour (%s)", running);
        fw_url[0] = '\0';
        free(buf);
        return ESP_OK;
    }

    ESP_LOGI(TAG, "%s %s (actuelle: %s)",
             force ? "Provisioning — OTA forcé:" : "Nouvelle version:",
             tag, running);

    if (!json_asset_url(buf, "firmware.bin", fw_url, fw_url_sz)) {
        ESP_LOGE(TAG, "firmware.bin introuvable dans les assets");
        free(buf);
        return ESP_FAIL;
    }

    free(buf);
    return ESP_OK;
}

void ota_manager_mark_valid(void)
{
    esp_ota_mark_app_valid_cancel_rollback();
}

ota_mgr_result_t ota_manager_check(void)
{
    // GitHub URL vient maintenant du fichier de config distant
    char api_url[256] = {0};
    const app_config_t *cfg = config_get();
    if (cfg->github_url[0] != '\0') {
        strncpy(api_url, cfg->github_url, sizeof(api_url) - 1);
    }

    if (api_url[0] == '\0') {
        ESP_LOGW(TAG, "github_url absent de la config distante");
        return OTA_MGR_NO_URL;
    }

    bool force = nvs_mgr_get_u32(NVS_NS_PROV, NVS_KEY_FORCE_OTA, 0) != 0;
    if (force) {
        ESP_LOGI(TAG, "Force OTA actif (premier boot après provisioning)");
    }

    char fw_url[512] = {0};
    if (resolve_firmware_url(api_url, fw_url, sizeof(fw_url), force) != ESP_OK) {
        return OTA_MGR_FAILED;  // flag conservé — retry au prochain boot
    }
    if (fw_url[0] == '\0') {
        return OTA_MGR_UP_TO_DATE;
    }

    if (force) {
        nvs_mgr_set_u32(NVS_NS_PROV, NVS_KEY_FORCE_OTA, 0);
    }

    ESP_LOGI(TAG, "Téléchargement: %.80s...", fw_url);
    led_indicator_set(LED_OTA);

    esp_http_client_config_t http_cfg = {
        .url               = fw_url,
        .timeout_ms        = 60000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .keep_alive_enable = true,
    };

    esp_https_ota_config_t ota_cfg = { .http_config = &http_cfg };

    esp_err_t err = esp_https_ota(&ota_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA échoué: %s", esp_err_to_name(err));
        return OTA_MGR_FAILED;
    }

    ESP_LOGI(TAG, "OTA réussi - redémarrage...");
    esp_restart();
    return OTA_MGR_UPDATED; // unreachable
}
