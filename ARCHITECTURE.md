# ESP32 Sensor Template — Architecture

## Vue d'ensemble

Template générique pour des projets ESP32 de type capteur (sensor nodes). Les appareils lisent leurs capteurs, poussent les données vers une base InfluxDB3 Core, et sont alimentés par batterie rechargée par panneau solaire.

La contrainte principale du template est de combiner **deep sleep** et **mise à jour firmware OTA distante** de façon fiable — une combinaison rarement bien implémentée.

---

## Choix technologiques

| Élément | Choix | Raison |
|---|---|---|
| Framework | ESP-IDF natif | APIs deep sleep et OTA natives, FreeRTOS, contrôle complet du cycle de boot |
| Outillage | PlatformIO + VS Code | Gestion des dépendances, multi-environnements, CI/CD |
| Langage | C | Requis par ESP-IDF |
| Provisioning | SoftAP + formulaire web | Fonctionne depuis n'importe quel téléphone, aucune app requise |
| Source OTA | GitHub Releases | CI/CD automatique via GitHub Actions, historique de versions |
| Config distante | HTTPS JSON sur serveur domestique | Contrôle total, zéro dépendance cloud externe |
| Base de données | InfluxDB3 Core (auto-hébergé) | Line protocol HTTP simple |

---

## Hardware supporté

Ce template est développé et testé exclusivement sur **ESP32-C6**. C'est le seul chip officiellement supporté.

| Chip | Support | Notes |
|---|---|---|
| ESP32-C6 | ✅ Supporté | Board de référence : Adafruit ESP32-C6 Feather STEMMA QT |
| ESP32-C3 | ⚠️ Non testé | En principe possible — adaptations requises (voir README) |
| ESP32-S3 | ⚠️ Non testé | En principe possible — adaptations requises (voir README) |
| ESP32 (original) | ⚠️ Non testé | En principe possible — adaptations requises (voir README) |
| ESP8266 | ❌ Non supporté | Pas d'ESP-IDF, écosystème en fin de vie |

### Adafruit ESP32-C6 Feather (board de référence)

| GPIO | Fonction | Notes |
|---|---|---|
| 9 | NeoPixel data (WS2812B) | RMT — pris en charge après `led_indicator_init()` |
| 20 | NeoPixel power enable | Actif HIGH |
| 15 | LED rouge | Disponible avant init NeoPixel — utilisée pour factory reset |

> **Note ESP32-C6 :** Contrairement à l'ESP32 original, le bouton RST cause un reset complet incluant le domaine RTC/LP. Les variables `RTC_DATA_ATTR` ne survivent **pas** aux presses RST sur ce chip — utiliser NVS pour tout état à persister entre resets.

---

## Cycle de vie d'un appareil

### 1. Premier déploiement

```
Flash USB (une seule fois, au bureau)
    ↓
Sur site — Provisioning SoftAP (automatique si NVS vide) :
    LED bleue clignote lentement = AP actif
    Connecter le téléphone au réseau WiFi "Setup-XXYYZZ" (derniers 3 octets MAC)
    Ouvrir http://192.168.4.1 dans le navigateur
    Formulaire de configuration :
        WiFi SSID   → liste déroulante des réseaux scannés + saisie manuelle
        Mot de passe WiFi
        GitHub Release URL  (pré-rempli : https://api.github.com/repos/)
        Config URL          (pré-rempli : https://votre-serveur.ddns.net/)
        Token d'accès config
    Soumettre → device sauvegarde en NVS → reboot → opération normale
```

### 2. Cycle normal (chaque réveil)

```
Boot / Réveil deep sleep
    ↓
Détection triple-RST (voir Factory reset)
    ↓
Connexion WiFi (timeout : 10s)
    ├─ Échec → sleep avec pénalité (intervalle × multiplicateur)
    ↓
GET config.json (HTTPS + Bearer token)
    └─ Si version différente → update NVS
    ↓
Check OTA GitHub Releases
    └─ Si nouveau firmware → download → reboot
    ↓
Lire capteurs (implémentation spécifique au projet)
    ↓
POST InfluxDB3 (line protocol)
    ↓
Calculer prochain intervalle (config × facteur batterie)
    ↓
Deep sleep
```

### 3. Factory reset — Triple RST avec annulation

Le factory reset efface tout le NVS (credentials WiFi, URLs, tokens). Il se déclenche en 3 presses RST rapides, avec une fenêtre d'annulation de 15 secondes pour éviter les effacements accidentels.

```
RST × 1  →  Boot normal
RST × 2  →  2 clignotements rouges (LED GPIO15) — indice : "encore un"
RST × 3  →  5 flashs rouges rapides → reboot
               ↓
         LED rouge clignote à 1Hz pendant 15 secondes
               ├─ RST pressé pendant le compte à rebours
               │       → Factory reset ANNULÉ
               │       → Boot normal avec credentials existants
               │
               └─ 15s écoulées sans action
                       → NVS effacé
                       → Reboot en mode provisioning (LED bleue)
```

**Comportements :**
- Power cycle pendant le compte à rebours → annulation automatique (sécurité)
- Les 3 RSTs doivent se faire avant que le device complète sa connexion WiFi (fenêtre ~10s)
- Une fois le NVS effacé, seul un re-provisioning permet de récupérer — il n'y a pas de backup

---

## Indicateur LED (NeoPixel WS2812B)

| État | Couleur | Motif | Visible en mode silencieux ? |
|---|---|---|---|
| `LED_BOOT` | Blanc | Fixe 300ms | Oui |
| `LED_PROV_WAIT` | Bleu | Lent (800ms) | Oui |
| `LED_PROV_ACTIVE` | Bleu | Fixe | Oui |
| `LED_WIFI_TIMEOUT` | Rouge | Lent (800ms) | Oui |
| `LED_OTA` | Magenta | Rapide (250ms) | Oui |
| `LED_ERROR` | Rouge | Fixe | Oui |
| `LED_ERROR_BLINK` | Rouge | Rapide (250ms) | Oui |
| `LED_WIFI_CONNECTING` | Jaune | Rapide (250ms) | **Non** |
| `LED_WIFI_OK` | Vert | Fixe | **Non** |

**Mode silencieux :** activé sur les réveils deep sleep (timer). Les états de progression (connecting, OK, demo) sont supprimés pour économiser l'énergie et éviter d'inutilement allumer les LEDs lors des cycles normaux.

**LED rouge GPIO15 :** utilisée exclusivement pour les retours visuels de factory reset (avant l'initialisation du NeoPixel).

---

## Stockage NVS

Le NVS (Non-Volatile Storage) est une partition flash séparée. Elle **survit aux mises à jour OTA** et à tous les types de reset sauf un effacement explicite.

### Namespace `prov` — Provisioning
*Configuré une fois sur site via le formulaire web. Modifiable uniquement par factory reset + re-provisioning.*

| Clé | Type | Description |
|---|---|---|
| `wifi_ssid` | str | SSID du réseau WiFi |
| `wifi_pass` | str | Mot de passe WiFi |
| `github_url` | str | URL API GitHub Releases |
| `config_url` | str | URL du fichier de config JSON |
| `cfg_token` | str | Bearer token pour config URL |

### Namespace `cfg` — Config distante (cache) + état interne
*Sources de vérité : fichier JSON distant pour la config, code firmware pour l'état interne.*

| Clé | Type | Description |
|---|---|---|
| `cfg_version` | u32 | Version config (détection changements) |
| `cfg_json` | str | JSON brut de la config distante — parsé en `app_config_t` via `config_get()` ; champs projet-spécifiques accessibles via `config_get_str()` / `config_get_int()` |
| `rst_count` | u32 | Compteur resets consécutifs (factory reset) |
| `pending_rst` | u32 | Flag : factory reset en attente de confirmation |

---

## Fichier de configuration distant

Hébergé sur le serveur domestique. Un fichier par appareil.

```
GET https://votre-serveur/configs/{device_name}.json
Authorization: Bearer {cfg_token}
```

### Format

```json
{
  "cfg_version": 1,
  "influx_url": "http://votre-serveur.ddns.net:8181",
  "influx_token": "token-capteurs-ici",
  "influx_bucket": "sensors",
  "sleep_interval": 300,
  "device_name": "station_meteo_toit",
  "batt_low_threshold": 20,
  "batt_low_multiplier": 3
}
```

> **`influx_url`** — URL de base InfluxDB 3 Core, port 8181, sans chemin. Le `influx_client` construit la route complète : `{influx_url}/api/v3/write_lp?database={influx_bucket}&precision=second`.
>
> **`influx_token`** — Token **capteurs** dédié (pas le token admin). Tous les boards de projet partagent ce token. En cas de rotation, créer un nouveau token capteurs, mettre à jour les fichiers de config, supprimer l'ancien. Le token admin sert uniquement aux opérations de gestion sur le serveur InfluxDB.

Les paramètres spécifiques au projet s'ajoutent dans ce même fichier.

### API d'accès dans le code

**Champs du template** — accessibles via la struct typée `app_config_t`, parsée une seule fois au premier accès. Une faute de frappe est une erreur de compilation.

```c
const app_config_t *cfg = config_get();
// cfg->sleep_interval    (uint32_t, secondes)
// cfg->device_name       (char[])
// cfg->influx_url        (char[])
// cfg->influx_token      (char[])
// cfg->influx_bucket     (char[])
// cfg->batt_low_threshold  (int32_t, %)
// cfg->batt_low_multiplier (int32_t)
```

**Champs projet-spécifiques** — accessibles via l'API JSON libre, sans aucune modification de `config_manager.c` :

```c
int32_t val = config_get_int("mon_parametre", valeur_par_defaut);
char    buf[64];
config_get_str("mon_autre_param", buf, sizeof(buf));
```

Les clés du template (`sleep_interval`, `device_name`, etc.) ne doivent pas être renommées dans le JSON — le firmware les cherche par nom exact. La liste complète est dans `src/config_manager/config_manager.h`.

---

## OTA — Mise à jour firmware

### Flux de publication

```
git tag v1.2.3
    ↓
GitHub Actions : build PlatformIO (ESP-IDF)
    ↓
GitHub Release créée automatiquement avec firmware.bin en pièce jointe
    ↓
Appareils détectent la nouvelle version au prochain réveil
```

### Flux sur l'appareil

1. GET `https://api.github.com/repos/{owner}/{repo}/releases/latest`
2. Comparer `tag_name` avec la version embarquée (`esp_app_get_description()`)
3. Si différent → télécharger le `.bin` via `esp_https_ota`
4. Reboot → nouveau firmware actif

### Contraintes techniques
- Bundle de certificats Mozilla embarqué (mbedTLS) pour valider HTTPS GitHub, InfluxDB, config serveur
- `esp_https_ota` configuré pour suivre les redirections (GitHub CDN)
- Deux partitions app OTA (`ota_0` / `ota_1`) — rollback automatique si le firmware ne valide pas son boot

---

## Composants du template

| Composant | État | Rôle |
|---|---|---|
| `main.c` | ✅ Implémenté | Orchestration boot, factory reset triple-RST |
| `led_indicator` | ✅ Implémenté | NeoPixel WS2812B, états LED, mode silencieux |
| `nvs_manager` | ✅ Implémenté | Abstraction lecture/écriture NVS (str + u32) |
| `wifi_manager` | ✅ Implémenté | Connexion WiFi STA, déclenchement provisioning |
| `softap_provisioning` | ✅ Implémenté | AP WiFi + scan réseaux + formulaire HTTP 192.168.4.1 |
| `ota_manager` | ✅ Implémenté | Vérification et téléchargement firmware GitHub Releases |
| `config_manager` | ✅ Implémenté | Fetch config JSON distant + cache NVS ; `config_get()` → struct typée `app_config_t` pour les champs du template ; `config_get_str()` / `config_get_int()` pour les champs projet-spécifiques |
| `influx_client` | ✅ Implémenté | POST line protocol vers InfluxDB3 |
| `battery_monitor` | ✅ Implémenté | Lecture tension ADC, calcul pourcentage (courbe LiPo) |
| `sleep_manager` | ✅ Implémenté | Deep sleep timer wakeup, intervalle NVS + multiplicateur batterie faible |
| `sensor_interface` | 🔲 À faire | Interface abstraite à implémenter par projet |

---

## Modèle de sécurité

| Donnée | En transit | Au repos |
|---|---|---|
| Credentials WiFi | SoftAP local (réseau fermé, pas d'Internet) | NVS (flash ESP32) |
| GitHub URL / Config URL | SoftAP local | NVS |
| Config access token | SoftAP local | NVS |
| Fichier config (tokens inclus) | HTTPS | Serveur domestique (contrôlé) |
| Token InfluxDB | HTTPS (config fetch) | NVS (cache) + serveur |

**Risque accepté :** Le fichier config JSON sur le serveur domestique contient des secrets en clair. Ce risque est jugé acceptable dans le contexte d'une infrastructure domestique contrôlée par l'utilisateur.

---

## Partition table (4MB flash)

```
nvs          24KB   0x9000   ← credentials + config cache (survit OTA)
phy_init      4KB   0xF000   ← calibration radio
ota_data      8KB   0x10000  ← métadonnées OTA actif
ota_0         2MB   0x20000  ← slot firmware A
ota_1         2MB   0x200000 ← slot firmware B
```

---

## Structure de projet (PlatformIO)

```
esp32-sensor-template/
├── platformio.ini              ← config boards, framework, flash size
├── partitions.csv              ← partition table custom 4MB
├── sdkconfig.defaults          ← config ESP-IDF (console USB, flash, TLS...)
├── CMakeLists.txt
└── src/
    ├── idf_component.yml       ← dépendances (led_strip ≥3.0)
    ├── CMakeLists.txt
    ├── main.c                  ← app_main(), orchestration, factory reset
    ├── led_indicator/          ← ✅ NeoPixel + LED rouge
    ├── nvs_manager/            ← ✅ abstraction NVS
    ├── wifi_manager/           ← ✅ connexion WiFi + déclenchement provisioning
    ├── softap_provisioning/    ← ✅ AP WiFi + formulaire web
    ├── ota_manager/            ← ✅ GitHub Releases + esp_https_ota
    ├── config_manager/         ← ✅ HTTPS GET + cache NVS
    ├── influx_client/          ← ✅ POST line protocol
    ├── battery_monitor/        ← ✅ ADC oneshot + courbe LiPo
    ├── sleep_manager/          ← ✅ deep sleep timer + battery penalty
    └── sensor_interface/       ← 🔲 interface abstraite, par projet
```

---

## Extensibilité

Chaque projet dérivé de ce template :
1. Implémente `sensor_interface` avec ses capteurs spécifiques
2. Ajoute ses paramètres projet dans le fichier config JSON distant
3. Lit les champs du template via `config_get()` (struct typée) et ses propres champs via `config_get_int()` / `config_get_str()` — sans modifier `config_manager.c`
4. Configure son `platformio.ini` (board, partitions)
5. Bénéficie du reste (OTA, provisioning, deep sleep, InfluxDB) sans modification
