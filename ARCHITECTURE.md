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
| Langage | C/C++ | Requis par ESP-IDF |
| Source OTA | GitHub Releases | CI/CD automatique via GitHub Actions, historique de versions |
| Config distante | HTTPS JSON sur serveur domestique | Contrôle total, zéro dépendance cloud externe |
| Base de données | InfluxDB3 Core (auto-hébergé) | Line protocol HTTP simple |

---

## Hardware supporté

| Chip | Support | Notes |
|---|---|---|
| ESP32 (original) | Complet | Board de dev : Adafruit Huzzah32 Feather |
| ESP32-S3 | Complet | Plus de RAM, BLE 5 amélioré |
| ESP32-C3 | Complet | Budget, RISC-V, BLE 5 |
| ESP32-C6 | Complet | WiFi 6, BLE 5.3, le plus moderne |
| ESP8266 | Non supporté | Pas d'ESP-IDF, écosystème en fin de vie |

---

## Cycle de vie d'un appareil

### 1. Premier déploiement

```
Flash USB (une seule fois, au bureau)
    ↓
Sur site — Provisioning BLE (automatique si NVS vide) :
    WiFi SSID + password
    GitHub release URL
    Config file URL
    Config access token
    ↓
Reboot → opération normale
```

### 2. Cycle normal (chaque réveil)

```
Boot / Réveil deep sleep
    ↓
Lire tension batterie (ADC)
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

### 3. Factory reset

Maintenir le bouton BOOT (GPIO0) pendant un reset → NVS effacé → retour en mode provisioning BLE.

---

## Stockage NVS

Le NVS (Non-Volatile Storage) est une partition flash séparée des partitions app. Elle **survit aux mises à jour OTA**.

### Catégorie A — Provisioning BLE
*Configuré une fois sur site. Modifiable uniquement par factory reset + re-provisioning.*

| Clé | Description |
|---|---|
| `wifi_ssid` | SSID du réseau WiFi |
| `wifi_password` | Mot de passe WiFi |
| `github_release_url` | URL de l'API GitHub Releases du projet |
| `config_url` | URL du fichier de config sur le serveur |
| `config_token` | Bearer token pour accéder au fichier config |

### Catégorie B — Config distante (cache NVS)
*Source de vérité : fichier JSON sur serveur. NVS = cache local (fallback si serveur inaccessible).*

| Clé | Description |
|---|---|
| `config_version` | Version du fichier config (pour détecter les changements) |
| `influx_url` | URL de l'instance InfluxDB3 |
| `influx_token` | Token d'authentification InfluxDB |
| `influx_bucket` | Bucket de destination |
| `sleep_interval_s` | Intervalle de sleep en secondes |
| `device_name` | Nom de l'appareil (utilisé comme tag InfluxDB) |
| `batt_low_threshold` | Seuil batterie faible (%) |
| `batt_low_multiplier` | Multiplicateur d'intervalle si batterie faible |

### Paramètres projet spécifiques
Chaque projet peut ajouter ses propres clés NVS via le fichier config distant.

---

## Fichier de configuration distant

Hébergé sur le serveur domestique. Un fichier par appareil.

```
GET https://serveur-local/configs/{device_name}.json
Authorization: Bearer {config_token}
```

### Format

```json
{
  "version": "1",
  "influx_url": "http://influxdb:8086",
  "influx_token": "...",
  "influx_bucket": "sensors",
  "sleep_interval_s": 300,
  "device_name": "station_meteo_toit",
  "batt_low_threshold": 20,
  "batt_low_multiplier": 3
}
```

Les paramètres spécifiques au projet s'ajoutent dans ce même fichier.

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
2. Comparer `tag_name` avec la version embarquée dans le firmware (`esp_app_get_description()`)
3. Si différent → télécharger le `.bin` via `esp_https_ota`
4. Reboot → nouveau firmware actif

### Contraintes techniques
- Certificat root CA (DigiCert) embarqué dans le firmware pour valider GitHub HTTPS
- `esp_https_ota` configuré pour suivre les redirections (GitHub CDN)
- Deux partitions app OTA (`ota_0` / `ota_1`) dans la partition table

---

## Composants du template

| Composant | Rôle |
|---|---|
| `boot_manager` | Distingue premier boot / réveil deep sleep / factory reset |
| `wifi_manager` | Connexion rapide (credentials NVS) + mode provisioning BLE |
| `ble_provisioning` | Réception des credentials initiaux via BLE (ESP-IDF `wifi_provisioning`) |
| `ota_manager` | Vérification et téléchargement firmware depuis GitHub Releases |
| `config_manager` | Fetch config JSON distant + cache NVS |
| `nvs_manager` | Couche d'abstraction lecture/écriture NVS |
| `influx_client` | POST line protocol vers InfluxDB3 |
| `battery_monitor` | Lecture tension via ADC, calcul pourcentage |
| `sleep_manager` | Calcul intervalle + entrée deep sleep propre |
| `sensor_interface` | Interface abstraite que chaque projet implémente |

---

## Modèle de sécurité

| Donnée | En transit | Au repos |
|---|---|---|
| Credentials WiFi | BLE (chiffré, local) | NVS (flash ESP32) |
| GitHub URL / Config URL | BLE | NVS |
| Config access token | BLE | NVS |
| Fichier config (tokens inclus) | HTTPS | Serveur domestique (contrôlé) |
| Token InfluxDB | HTTPS (config fetch) | NVS (cache) + serveur |

**Risque accepté :** Le fichier config JSON sur le serveur domestique contient des secrets en clair. Ce risque est jugé acceptable dans le contexte d'une infrastructure domestique contrôlée par l'utilisateur.

---

## Partition table

```
nvs          4KB    ← credentials + config cache (survit OTA)
phy_init     4KB    ← calibration radio
ota_data    32KB    ← métadonnées OTA actif
ota_0        2MB    ← slot firmware A
ota_1        2MB    ← slot firmware B
```

---

## Structure de projet (PlatformIO)

```
esp32-sensor-template/
├── platformio.ini          ← config boards, framework, dépendances
├── partitions.csv          ← partition table custom
├── CMakeLists.txt
├── src/
│   ├── main.c              ← app_main(), orchestration du cycle
│   ├── boot_manager/
│   ├── wifi_manager/
│   ├── ble_provisioning/
│   ├── ota_manager/
│   ├── config_manager/
│   ├── nvs_manager/
│   ├── influx_client/
│   ├── battery_monitor/
│   ├── sleep_manager/
│   └── sensor_interface/   ← interface abstraite
├── components/             ← composants projet-spécifiques
└── .github/
    └── workflows/
        └── release.yml     ← build + publish GitHub Release sur git tag
```

---

## Extensibilité

Chaque projet dérivé de ce template :
1. Implémente `sensor_interface` avec ses capteurs spécifiques
2. Ajoute ses paramètres dans le fichier config JSON distant
3. Configure son `platformio.ini` (board, partitions)
4. Bénéficie du reste (OTA, provisioning, deep sleep, InfluxDB) sans modification
