#include "influx_client.h"
#include "nvs_manager/nvs_manager.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <string.h>
#include <stdio.h>

#define TAG "influx"

esp_err_t influx_client_post_line(const char *line)
{
    char base_url[256] = {0};
    char token[128]    = {0};
    char bucket[64]    = {0};

    nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_INFLUX_URL,    base_url, sizeof(base_url));
    nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_INFLUX_TOKEN,  token,    sizeof(token));
    nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_INFLUX_BUCKET, bucket,   sizeof(bucket));

    if (base_url[0] == '\0' || bucket[0] == '\0') {
        ESP_LOGW(TAG, "InfluxDB non configuré en NVS");
        return ESP_ERR_INVALID_STATE;
    }

    // InfluxDB 3 Core: POST /api/v3/write_lp?database=<bucket>
    char url[384];
    snprintf(url, sizeof(url), "%s/api/v3/write_lp?database=%s&precision=second",
             base_url, bucket);

    char auth[160];
    snprintf(auth, sizeof(auth), "Bearer %s", token);

    esp_http_client_config_t cfg = {
        .url               = url,
        .method            = HTTP_METHOD_POST,
        .timeout_ms        = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_header(client, "Authorization", auth);
    esp_http_client_set_header(client, "Content-Type",  "text/plain; charset=utf-8");
    esp_http_client_set_post_field(client, line, strlen(line));

    esp_err_t err    = esp_http_client_perform(client);
    int       status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP POST échoué: %s", esp_err_to_name(err));
        return err;
    }

    // InfluxDB 3 retourne 204 No Content sur succès
    if (status != 200 && status != 204) {
        ESP_LOGE(TAG, "InfluxDB erreur HTTP %d", status);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Ligne envoyée (HTTP %d)", status);
    return ESP_OK;
}
