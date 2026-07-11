#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LED_OFF,
    // -- Toujours visibles (alertes) --
    LED_BOOT,           // Blanc fixe    — premier démarrage / reset manuel
    LED_PROV_WAIT,      // Bleu lent     — AP actif, attente connexion téléphone
    LED_PROV_ACTIVE,    // Bleu fixe     — téléphone connecté, formulaire en cours
    LED_WIFI_TIMEOUT,   // Rouge lent    — WiFi timeout
    LED_OTA,            // Magenta rapide— mise à jour en cours
    LED_ERROR,          // Rouge fixe    — erreur
    LED_ERROR_BLINK,    // Rouge rapide  — erreur critique
    LED_CONFIG_ERROR,   // Cyan lent     — config distante inaccessible
    LED_OTA_ERROR,      // Orange rapide — OTA échoué
    // -- Supprimés en mode silencieux (wakeup normal) --
    LED_WIFI_CONNECTING,// Jaune rapide  — tentative WiFi
    LED_WIFI_OK,        // Vert fixe     — connecté (3s puis off)
} led_state_t;

void led_indicator_init(void);
void led_indicator_set(led_state_t state);
void led_indicator_silence(bool silent);
