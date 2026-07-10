#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

// -------------------------------------------------------
// Namespaces NVS (max 15 chars)
// -------------------------------------------------------
#define NVS_NS_PROV   "prov"   // Provisioning BLE: WiFi, URLs, tokens d'accès
#define NVS_NS_CFG    "cfg"    // Config distante: intervalle, device name, influx

// -------------------------------------------------------
// Clés - Provisioning (NVS_NS_PROV)
// -------------------------------------------------------
#define NVS_KEY_WIFI_SSID      "wifi_ssid"      // SSID du réseau WiFi
#define NVS_KEY_WIFI_PASS      "wifi_pass"      // Mot de passe WiFi
#define NVS_KEY_GITHUB_URL     "github_url"     // URL API GitHub Releases
#define NVS_KEY_CONFIG_URL     "config_url"     // URL fichier config JSON
#define NVS_KEY_CONFIG_TOKEN   "cfg_token"      // Bearer token pour config URL

// -------------------------------------------------------
// Clés - Démonstration (NVS_NS_CFG)
// -------------------------------------------------------
#define NVS_KEY_BLINK_MS       "blink_ms"       // Fréquence clignotement LED (ms)

// -------------------------------------------------------
// Clés - Config distante (NVS_NS_CFG)
// -------------------------------------------------------
#define NVS_KEY_CFG_VERSION    "cfg_version"    // Version config (détection changement)
#define NVS_KEY_SLEEP_INTERVAL "sleep_s"        // Intervalle deep sleep en secondes
#define NVS_KEY_DEVICE_NAME    "device_name"    // Nom du device (tag InfluxDB)
#define NVS_KEY_INFLUX_URL     "influx_url"     // URL instance InfluxDB3
#define NVS_KEY_INFLUX_TOKEN   "influx_token"   // Token auth InfluxDB
#define NVS_KEY_INFLUX_BUCKET  "influx_bucket"  // Bucket InfluxDB
#define NVS_KEY_BATT_LOW_THR   "batt_low_thr"   // Seuil batterie faible (%)
#define NVS_KEY_BATT_LOW_MUL   "batt_low_mul"   // Multiplicateur intervalle batt faible

// -------------------------------------------------------
// Valeurs par défaut
// -------------------------------------------------------
#define NVS_DEFAULT_SLEEP_S     300   // 5 minutes
#define NVS_DEFAULT_BATT_THR    20    // 20%
#define NVS_DEFAULT_BATT_MUL    3     // x3 si batterie faible

// -------------------------------------------------------
// API
// -------------------------------------------------------
esp_err_t nvs_mgr_set_str(const char *ns, const char *key, const char *value);
esp_err_t nvs_mgr_get_str(const char *ns, const char *key, char *buf, size_t buf_len);

esp_err_t nvs_mgr_set_u32(const char *ns, const char *key, uint32_t value);
uint32_t  nvs_mgr_get_u32(const char *ns, const char *key, uint32_t default_val);

bool      nvs_mgr_has_key(const char *ns, const char *key);
bool      nvs_mgr_is_provisioned(void);  // Vérifie si WiFi SSID + config URL existent
esp_err_t nvs_mgr_erase_all(void);
