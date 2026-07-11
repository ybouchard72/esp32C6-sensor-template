#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Typed struct for all well-known template config fields.
// Populated once from the cached JSON at first access.
// Use config_get_str() / config_get_int() for project-specific fields only.
typedef struct {
    uint32_t sleep_interval;       // seconds between measurements (default 300)
    int32_t  batt_low_threshold;   // % below which battery penalty activates (default 20)
    int32_t  batt_low_multiplier;  // sleep_interval multiplier when battery low (default 3)
    char     device_name[64];
    char     influx_url[256];
    char     influx_token[128];
    char     influx_bucket[64];
    char     github_url[256];      // GitHub releases API URL — lu depuis le JSON de config
} app_config_t;

typedef enum {
    CONFIG_MGR_OK,
    CONFIG_MGR_NO_URL,
    CONFIG_MGR_HTTP_FAIL,
    CONFIG_MGR_PARSE_FAIL,
    CONFIG_MGR_NO_CHANGE,
} config_mgr_result_t;

// Fetches JSON config from the remote URL and caches it in NVS.
// Skips write if cfg_version is unchanged.
config_mgr_result_t config_manager_fetch(void);

// Returns a pointer to the typed config struct.
// Loads and parses from NVS cache on first call.
const app_config_t *config_get(void);

// Read a value from the cached config JSON.
// Use only for project-specific fields not present in app_config_t.
bool    config_get_str(const char *key, char *out, size_t sz);
int32_t config_get_int(const char *key, int32_t default_val);
