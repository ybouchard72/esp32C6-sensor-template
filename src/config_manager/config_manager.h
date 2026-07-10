#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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

// Read a value from the cached config JSON.
// Returns default_val / false if the key is absent or config not loaded.
bool    config_get_str(const char *key, char *out, size_t sz);
int32_t config_get_int(const char *key, int32_t default_val);
