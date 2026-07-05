#pragma once

typedef enum {
    CONFIG_MGR_OK,
    CONFIG_MGR_NO_URL,
    CONFIG_MGR_HTTP_FAIL,
    CONFIG_MGR_PARSE_FAIL,
    CONFIG_MGR_NO_CHANGE,
} config_mgr_result_t;

// Fetches JSON config from the remote URL stored in NVS and updates NVS_NS_CFG.
// Skips write if cfg_version is unchanged.
config_mgr_result_t config_manager_fetch(void);
