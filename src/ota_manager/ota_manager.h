#pragma once

typedef enum {
    OTA_MGR_UP_TO_DATE,
    OTA_MGR_UPDATED,   // Nouveau firmware flashé — device reboot, ne retourne jamais
    OTA_MGR_FAILED,
    OTA_MGR_NO_URL,
} ota_mgr_result_t;

// À appeler dès que le WiFi est connecté — confirme au bootloader que ce
// firmware fonctionne et annule le rollback automatique.
void ota_manager_mark_valid(void);

// Vérifie la dernière release GitHub et met à jour si nécessaire.
// En cas de mise à jour réussie, ne retourne jamais (esp_restart() interne).
ota_mgr_result_t ota_manager_check(void);
