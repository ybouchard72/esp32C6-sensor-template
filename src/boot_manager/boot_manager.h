#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BOOT_REASON_FIRST_BOOT,       // Premier démarrage après power cycle
    BOOT_REASON_DEEP_SLEEP_WAKE,  // Réveil depuis deep sleep (normal)
    BOOT_REASON_RESET,            // Reset manuel (continue l'opération normale)
    BOOT_REASON_FACTORY_RESET,    // Bouton BOOT maintenu 3s = effacer NVS + re-provisioning
} boot_reason_t;

void          boot_manager_init(void);
boot_reason_t boot_manager_get_reason(void);
uint32_t      boot_manager_get_boot_count(void);
uint32_t      boot_manager_get_wifi_fail_count(void);
void          boot_manager_on_wifi_success(void);
void          boot_manager_on_wifi_fail(void);
