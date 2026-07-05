#pragma once

#include "esp_err.h"
#include <stdbool.h>

typedef enum {
    WIFI_MGR_OK,
    WIFI_MGR_TIMEOUT,
    WIFI_MGR_FAILED,
} wifi_mgr_result_t;

// Initialise le stack WiFi (à appeler une seule fois au boot)
esp_err_t wifi_manager_init(void);

// Connecte au WiFi depuis NVS, ou lance BLE provisioning si non provisionné.
// timeout_ms : temps max d'attente pour la connexion (0 = attente infinie)
wifi_mgr_result_t wifi_manager_connect(uint32_t timeout_ms);

// Déconnecte proprement avant deep sleep
void wifi_manager_disconnect(void);

bool wifi_manager_is_connected(void);
