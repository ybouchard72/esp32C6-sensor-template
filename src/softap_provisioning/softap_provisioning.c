#include "softap_provisioning.h"
#include "nvs_manager/nvs_manager.h"
#include "led_indicator/led_indicator.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define TAG              "softap_prov"
#define AP_MAX_CONN      4
#define MAX_POST_SIZE    2048
#define PROV_DONE_BIT    BIT0
#define MAX_SCAN_APS     15

// Valeurs pré-remplies — modifier selon le déploiement
#define GITHUB_URL_DEFAULT  "https://api.github.com/repos/"
#define CONFIG_URL_DEFAULT  "https://tourignybouchard.ddns.net/"

static EventGroupHandle_t s_done = NULL;
static httpd_handle_t     s_http = NULL;

// <option> elements built at scan time (no outer tag — embedded in <select>)
#define SCAN_BUF_SIZE 2048
static char s_scan_opts[SCAN_BUF_SIZE] = {0};

// -------------------------------------------------------
// HTML
// -------------------------------------------------------
// Placeholders dans l'ordre : device_name, select_options, github_url, config_url
static const char FORM_HTML[] =
    "<!DOCTYPE html><html lang='fr'><head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Configuration</title>"
    "<style>"
    "*{box-sizing:border-box;margin:0;padding:0}"
    "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;"
    "background:#f2f2f7;padding:20px;min-height:100%%}"
    ".card{background:#fff;border-radius:16px;padding:24px;"
    "max-width:420px;margin:0 auto}"
    "h2{font-size:1.25em;color:#1c1c1e;margin-bottom:4px}"
    ".sub{color:#8e8e93;font-size:.83em;margin-bottom:16px}"
    ".sec{font-size:.72em;font-weight:700;text-transform:uppercase;"
    "letter-spacing:.07em;color:#6e6e73;margin:18px 0 8px;"
    "padding-top:14px;border-top:1px solid #e5e5ea}"
    ".sec:first-of-type{border-top:none;margin-top:4px;padding-top:0}"
    "label{display:block;font-size:.88em;color:#3a3a3c;margin-bottom:3px}"
    "input{width:100%%;padding:10px 13px;border:1px solid #e5e5ea;"
    "border-radius:10px;font-size:.95em;background:#fafafa;"
    "margin-bottom:12px;outline:none;-webkit-appearance:none;appearance:none;"
    "font-family:inherit}"
    "select{width:100%%;padding:10px 13px;border:1px solid #e5e5ea;"
    "border-radius:10px;font-size:.95em;background:#fafafa;"
    "margin-bottom:12px;outline:none;font-family:inherit;color:#1c1c1e}"
    "input:focus,select:focus{border-color:#007aff;background:#fff}"
    ".hint{color:#8e8e93;font-size:.78em;margin:-4px 0 12px;line-height:1.4}"
    "button{width:100%%;padding:14px;background:#007aff;color:#fff;"
    "border:none;border-radius:12px;font-size:1.05em;"
    "font-weight:600;cursor:pointer;margin-top:4px}"
    "</style></head><body>"
    "<div class='card'>"
    "<h2>Configuration appareil</h2>"
    "<p class='sub'>%s &nbsp;·&nbsp; 192.168.4.1</p>"
    "<form method='POST' action='/provision'>"
    "<div class='sec'>R&#233;seau WiFi</div>"
    "<label>SSID</label>"
    "<select id='ss' onchange='sc(this)'>"
    "<option value=''>S&#233;lectionner un r&#233;seau...</option>"
    "%s"
    "<option value='__'>Autre r&#233;seau...</option>"
    "</select>"
    "<input id='st' name='ssid' type='text' placeholder='SSID du r&#233;seau' autocomplete='off'>"
    "<script>"
    "var s=document.getElementById('ss'),t=document.getElementById('st');"
    "if(s.options.length>2){t.style.display='none';}else{s.style.display='none';t.required=true;}"
    "function sc(x){if(x.value==='__'){t.style.display='block';t.value='';t.required=true;t.focus();}else{t.style.display='none';t.value=x.value;t.required=false;}}"
    "</script>"
    "<label>Mot de passe</label>"
    "<input name='pass' type='password' autocomplete='new-password'>"
    "<div class='sec'>Firmware OTA</div>"
    "<label>GitHub Release URL</label>"
    "<input name='github_url' type='text' value='%s'>"
    "<div class='sec'>Configuration distante</div>"
    "<label>Config URL</label>"
    "<input name='config_url' type='text' value='%s'>"
    "<label>Token d&#39;acc&#232;s</label>"
    "<input name='cfg_token' type='password'>"
    "<div class='sec'>D&#233;monstration</div>"
    "<label>Fr&#233;quence clignotement LED (ms)</label>"
    "<input name='blink_ms' type='number' min='100' max='3000' value='500'>"
    "<p class='hint'>Apr&#232;s connexion, la LED verte clignotera &#224; cet intervalle (10 fois)</p>"
    "<button type='submit'>Enregistrer &#x2192;</button>"
    "</form></div></body></html>";

static const char SUCCESS_HTML[] =
    "<!DOCTYPE html><html lang='fr'><head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Configur&#233;</title>"
    "<style>"
    "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif;"
    "background:#f2f2f7;display:flex;align-items:center;"
    "justify-content:center;min-height:100vh;margin:0}"
    ".card{background:#fff;border-radius:16px;padding:40px 28px;"
    "max-width:360px;text-align:center}"
    "h2{color:#34c759;margin-bottom:10px}"
    "p{color:#8e8e93;font-size:.95em;line-height:1.5}"
    "</style></head><body>"
    "<div class='card'>"
    "<h2>&#x2705; Configuration sauvegard&#233;e</h2>"
    "<p>L&#39;appareil va se connecter au WiFi.<br>"
    "Vous pouvez fermer cette page.</p>"
    "</div></body></html>";

// -------------------------------------------------------
// Scan WiFi → construit s_scan_opts
// -------------------------------------------------------

// Ajoute str dans buf à pos, en échappant les chars HTML sensibles dans un attribut
static size_t append_attr(char *buf, size_t pos, size_t max, const char *str)
{
    while (*str && pos < max - 7) {
        switch (*str) {
            case '\'': memcpy(buf + pos, "&#39;", 5); pos += 5; break;
            case '&':  memcpy(buf + pos, "&amp;", 5); pos += 5; break;
            case '<':  memcpy(buf + pos, "&lt;",  4); pos += 4; break;
            case '>':  memcpy(buf + pos, "&gt;",  4); pos += 4; break;
            default:   buf[pos++] = *str; break;
        }
        str++;
    }
    return pos;
}

static void scan_networks(void)
{
    s_scan_opts[0] = '\0';

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();

    esp_err_t err = esp_wifi_scan_start(NULL, true);  // NULL = paramètres par défaut, bloquant
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Scan échoué: %s", esp_err_to_name(err));
        esp_wifi_stop();
        return;
    }

    uint16_t count = MAX_SCAN_APS;
    wifi_ap_record_t *aps = malloc(count * sizeof(wifi_ap_record_t));
    if (!aps) { esp_wifi_stop(); return; }

    esp_wifi_scan_get_ap_records(&count, aps);
    ESP_LOGI(TAG, "%u réseau(x) trouvé(s)", count);

    // Résultats déjà triés par RSSI (meilleur signal en premier) par l'API
    size_t pos = 0;

    char seen[MAX_SCAN_APS][33];
    int  seen_n = 0;

    for (uint16_t i = 0; i < count && pos < SCAN_BUF_SIZE - 120; i++) {
        const char *ssid = (const char *)aps[i].ssid;
        if (strlen(ssid) == 0) continue;

        // Dédoublonner (même SSID, plusieurs points d'accès)
        bool dup = false;
        for (int j = 0; j < seen_n; j++) {
            if (strcmp(seen[j], ssid) == 0) { dup = true; break; }
        }
        if (dup) continue;
        if (seen_n < MAX_SCAN_APS) {
            strncpy(seen[seen_n], ssid, 32);
            seen[seen_n][32] = '\0';
            seen_n++;
        }

        // <option value='SSID'>SSID</option>
        memcpy(s_scan_opts + pos, "<option value='", 15); pos += 15;
        pos = append_attr(s_scan_opts, pos, SCAN_BUF_SIZE, ssid);
        memcpy(s_scan_opts + pos, "'>", 2); pos += 2;
        pos = append_attr(s_scan_opts, pos, SCAN_BUF_SIZE, ssid);
        memcpy(s_scan_opts + pos, "</option>", 9); pos += 9;
    }

    s_scan_opts[pos] = '\0';
    free(aps);
    esp_wifi_stop();

    ESP_LOGI(TAG, "Options select: %zu octets, %d réseau(x)", strlen(s_scan_opts), seen_n);
}

// -------------------------------------------------------
// Utilitaires parsing formulaire
// -------------------------------------------------------
static void url_decode(char *dst, const char *src, size_t max_len)
{
    size_t i = 0;
    while (*src && i < max_len - 1) {
        if (*src == '%' && src[1] && src[2]) {
            char hex[3] = { src[1], src[2], '\0' };
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static void parse_field(const char *body, const char *key,
                        char *val, size_t val_len)
{
    val[0] = '\0';
    char search[64];
    snprintf(search, sizeof(search), "%s=", key);
    const char *p = strstr(body, search);
    if (!p) return;
    p += strlen(search);

    const char *end = strchr(p, '&');
    size_t raw_len = end ? (size_t)(end - p) : strlen(p);
    if (raw_len >= 512) raw_len = 511;

    char raw[512] = {0};
    memcpy(raw, p, raw_len);
    url_decode(val, raw, val_len);
}

// -------------------------------------------------------
// Handlers HTTP
// -------------------------------------------------------
static esp_err_t form_get_handler(httpd_req_t *req)
{
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_AP, mac);
    char name[16];
    snprintf(name, sizeof(name), "Setup-%02X%02X%02X", mac[3], mac[4], mac[5]);

    size_t html_len = sizeof(FORM_HTML) + SCAN_BUF_SIZE + 128;
    char *html = malloc(html_len);
    if (!html) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OOM");
        return ESP_FAIL;
    }

    snprintf(html, html_len, FORM_HTML,
             name,
             s_scan_opts,
             GITHUB_URL_DEFAULT,
             CONFIG_URL_DEFAULT);

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, html, (ssize_t)strlen(html));
    free(html);
    return ESP_OK;
}

static esp_err_t provision_post_handler(httpd_req_t *req)
{
    char *body = malloc(MAX_POST_SIZE);
    if (!body) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OOM");
        return ESP_FAIL;
    }

    int len = httpd_req_recv(req, body, MAX_POST_SIZE - 1);
    if (len <= 0) {
        free(body);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Aucune donnée");
        return ESP_FAIL;
    }
    body[len] = '\0';

    char val[256];

    parse_field(body, "ssid",       val, sizeof(val));
    nvs_mgr_set_str(NVS_NS_PROV, NVS_KEY_WIFI_SSID,    val);
    ESP_LOGI(TAG, "SSID: %s", val);

    parse_field(body, "pass",       val, sizeof(val));
    nvs_mgr_set_str(NVS_NS_PROV, NVS_KEY_WIFI_PASS,    val);

    parse_field(body, "github_url", val, sizeof(val));
    nvs_mgr_set_str(NVS_NS_PROV, NVS_KEY_GITHUB_URL,   val);
    ESP_LOGI(TAG, "GitHub URL: %s", val);

    parse_field(body, "config_url", val, sizeof(val));
    nvs_mgr_set_str(NVS_NS_PROV, NVS_KEY_CONFIG_URL,   val);
    ESP_LOGI(TAG, "Config URL: %s", val);

    parse_field(body, "cfg_token",  val, sizeof(val));
    nvs_mgr_set_str(NVS_NS_PROV, NVS_KEY_CONFIG_TOKEN, val);

    // Démonstration : fréquence clignotement LED
    parse_field(body, "blink_ms", val, sizeof(val));
    uint32_t blink_ms = (uint32_t)atoi(val);
    if (blink_ms < 100)  blink_ms = 100;
    if (blink_ms > 3000) blink_ms = 3000;
    nvs_mgr_set_u32(NVS_NS_CFG, NVS_KEY_BLINK_MS, blink_ms);
    ESP_LOGI(TAG, "blink_ms: %"PRIu32, blink_ms);

    free(body);

    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, SUCCESS_HTML, sizeof(SUCCESS_HTML) - 1);

    xEventGroupSetBits(s_done, PROV_DONE_BIT);
    return ESP_OK;
}

static esp_err_t redirect_handler(httpd_req_t *req, httpd_err_code_t err)
{
    (void)err;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

// -------------------------------------------------------
// Événements AP (LED)
// -------------------------------------------------------
static void ap_event_handler(void *arg, esp_event_base_t base,
                             int32_t id, void *data)
{
    if (id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "Téléphone connecté");
        led_indicator_set(LED_PROV_ACTIVE);
    } else if (id == WIFI_EVENT_AP_STADISCONNECTED) {
        ESP_LOGI(TAG, "Téléphone déconnecté");
        led_indicator_set(LED_PROV_WAIT);
    }
}

// -------------------------------------------------------
// API publique
// -------------------------------------------------------
esp_err_t softap_provisioning_start(void)
{
    // 1. Scanner les réseaux avant de démarrer l'AP
    ESP_LOGI(TAG, "Scan des réseaux WiFi...");
    scan_networks();

    // 2. Démarrer l'AP
    s_done = xEventGroupCreate();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_AP, mac);
    char ssid[16];
    snprintf(ssid, sizeof(ssid), "Setup-%02X%02X%02X", mac[3], mac[4], mac[5]);

    wifi_config_t ap_cfg = {
        .ap = {
            .channel        = 1,
            .authmode       = WIFI_AUTH_OPEN,
            .max_connection = AP_MAX_CONN,
        },
    };
    strncpy((char *)ap_cfg.ap.ssid, ssid, sizeof(ap_cfg.ap.ssid));

    esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED,    ap_event_handler, NULL);
    esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED, ap_event_handler, NULL);

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    esp_wifi_start();

    ESP_LOGI(TAG, "AP démarré: SSID=%s  →  ouvrir 192.168.4.1", ssid);
    led_indicator_set(LED_PROV_WAIT);

    // 3. Démarrer le serveur HTTP
    httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
    http_cfg.lru_purge_enable = true;

    if (httpd_start(&s_http, &http_cfg) == ESP_OK) {
        httpd_uri_t get  = { .uri = "/",          .method = HTTP_GET,  .handler = form_get_handler };
        httpd_uri_t post = { .uri = "/provision", .method = HTTP_POST, .handler = provision_post_handler };
        httpd_register_uri_handler(s_http, &get);
        httpd_register_uri_handler(s_http, &post);
        httpd_register_err_handler(s_http, HTTPD_404_NOT_FOUND, redirect_handler);
    }

    // 4. Attendre soumission du formulaire
    xEventGroupWaitBits(s_done, PROV_DONE_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(2000));  // Laisser le navigateur afficher la page succès

    // 5. Nettoyage
    httpd_stop(s_http);
    s_http = NULL;
    esp_wifi_stop();

    esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED,    ap_event_handler);
    esp_event_handler_unregister(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED, ap_event_handler);
    vEventGroupDelete(s_done);
    s_done = NULL;

    ESP_LOGI(TAG, "Provisioning terminé");
    return ESP_OK;
}
