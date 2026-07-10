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
#define NVS_KEY_FORCE_OTA      "force_ota"      // Posé après provisioning — force OTA au prochain boot

// -------------------------------------------------------
// Clés - Config distante (NVS_NS_CFG)
// -------------------------------------------------------
#define NVS_KEY_CFG_VERSION    "cfg_version"    // Version config (détection changement)
#define NVS_KEY_CFG_JSON       "cfg_json"       // JSON brut de la config distante (cache)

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
