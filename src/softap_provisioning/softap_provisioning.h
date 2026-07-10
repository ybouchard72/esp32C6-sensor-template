#pragma once
#include "esp_err.h"

// Démarre le provisioning SoftAP.
// Crée un AP WiFi "Setup-XXYYZZ", héberge un formulaire HTTP sur 192.168.4.1.
// Bloque jusqu'à la soumission du formulaire, sauvegarde tout en NVS, puis retourne.
esp_err_t softap_provisioning_start(void);
