#pragma once

typedef enum {
    OTA_MGR_UP_TO_DATE,
    OTA_MGR_UPDATED,   // new firmware flashed; device will reboot — never returns to caller
    OTA_MGR_FAILED,
    OTA_MGR_NO_URL,
} ota_mgr_result_t;

// Checks GitHub Releases API for a newer firmware.bin.
// If found, downloads and flashes it, then calls esp_restart().
ota_mgr_result_t ota_manager_check(void);
