# ESP32 Sensor Template

Template prêt pour la production pour des nœuds capteurs ESP32 alimentés sur batterie. Basé sur ESP-IDF (pas Arduino), il gère toute l'infrastructure commune afin que chaque nouveau projet n'ait besoin que du code spécifique au capteur.

**Ce que vous obtenez d'emblée :**
- Provisioning SoftAP (connexion par téléphone, aucune application requise)
- Configuration distante via JSON sur HTTPS
- Mises à jour OTA automatiques via GitHub Releases
- Envoi de données vers InfluxDB 3 Core
- Surveillance de la batterie avec pénalité de sommeil en cas de batterie faible
- Réinitialisation d'usine (triple pression du bouton RST)
- Deep sleep entre les cycles de mesure

Consultez [ARCHITECTURE.md](ARCHITECTURE.md) pour les détails des composants, les états LED, la référence des clés NVS et le flux de démarrage.

---

## Exemple concret — Nœud Blink

Pour rendre cela concret, le tutoriel ci-dessous construit un **Nœud Blink** : un appareil qui fait clignoter sa LED à une fréquence configurable, rapporte cette fréquence et le niveau de batterie vers InfluxDB, et met à jour son propre firmware automatiquement. C'est trivial comme capteur, mais il exerce toutes les fonctionnalités du template.

---

## Prérequis

- [PlatformIO](https://platformio.org/install/cli) avec la plateforme ESP-IDF 6.x
- Une carte ESP32-C6 (référence : Adafruit ESP32-C6 Feather STEMMA QT)
- Un compte GitHub (pour les releases OTA)
- Un serveur accessible en HTTPS pour les fichiers de config (un serveur maison avec DDNS fonctionne très bien)
- Une instance InfluxDB 3 Core

---

## Étape 1 — Forker et configurer

```bash
# Forker ce dépôt sur GitHub, puis cloner votre fork
git clone https://github.com/VOTRE_UTILISATEUR/VOTRE_PROJET.git
cd VOTRE_PROJET
```

Modifier `platformio.ini` pour définir votre carte et le nom d'environnement :

```ini
[env:feather_esp32c6]
platform   = espressif32
board      = esp32-c6-devkitc-1   ; PlatformIO n'a pas encore d'ID Adafruit C6 — même chip
framework  = espidf

monitor_speed   = 115200
upload_speed    = 460800
board_build.partitions = partitions.csv
board_build.flash_size = 4MB
board_upload.flash_size = 4MB
```

Définir la version initiale du firmware dans `sdkconfig.defaults` :

```
CONFIG_APP_PROJECT_VER="0.0.1"
```

Cette valeur doit correspondre à votre premier tag git (`v0.0.1`). Le système OTA compare cette chaîne avec les tags de release GitHub pour décider s'il doit mettre à jour.

---

## Étape 2 — Ajouter le code capteur

Ouvrir `src/main.c` et trouver le bloc TODO vers le bas :

```c
// TODO: battery_monitor_init() + sensor_read() + influx_client_post_line()
```

Remplacer par le code de mesure. Pour l'exemple du Nœud Blink :

```c
// Lire la batterie
battery_monitor_init();
int batt_pct = battery_monitor_get_percent();

// Lire le "capteur" — ici, la valeur blink_ms depuis le NVS
uint32_t blink_ms = nvs_mgr_get_u32(NVS_NS_CFG, NVS_KEY_BLINK_MS, 500);

// Récupérer le nom d'appareil depuis la config
char device[64] = {0};
nvs_mgr_get_str(NVS_NS_CFG, NVS_KEY_DEVICE_NAME, device, sizeof(device));
if (device[0] == '\0') snprintf(device, sizeof(device), "blink_node");

// Construire la ligne InfluxDB et l'envoyer
char line[128];
snprintf(line, sizeof(line),
    "blink,device=%s blink_ms=%u,battery_pct=%d",
    device, (unsigned)blink_ms, batt_pct);
influx_client_post_line(line);
```

Pour un vrai capteur (ex. BME280 sur le port STEMMA QT) :

```c
battery_monitor_init();
bme280_data_t data;
bme280_read(&data);

char line[256];
snprintf(line, sizeof(line),
    "environment,device=%s temp=%.2f,humidity=%.2f,pressure=%.1f,battery_pct=%d",
    device, data.temperature, data.humidity, data.pressure,
    battery_monitor_get_percent());
influx_client_post_line(line);
```

---

## Étape 3 — Configurer GitHub Actions

Le fichier `.github/workflows/release.yml` est déjà inclus dans le template. Il compile le firmware à chaque tag de version et attache `firmware.bin` à une Release GitHub — c'est exactement ce que le système OTA surveille.

Le point clé du workflow :

```yaml
- name: Définir la version du firmware depuis le tag
  run: |
    VERSION="${GITHUB_REF_NAME#v}"
    sed -i "s/CONFIG_APP_PROJECT_VER=.*/CONFIG_APP_PROJECT_VER=\"${VERSION}\"/" sdkconfig.defaults
```

> Cette étape retire le `v` du tag (ex. `v0.0.2` → `0.0.2`) et l'écrit dans `sdkconfig.defaults` avant la compilation. Cela garantit que la version embarquée dans le firmware correspond au tag de release, ce qui permet à l'OTA de comparer correctement.

---

## Étape 4 — Préparer le serveur de configuration

Héberger un fichier JSON par appareil, accessible via HTTPS. Le device le récupère à chaque réveil et ne met à jour son cache NVS que si `cfg_version` a changé.

**Exemple d'URL :** `https://votre-serveur.ddns.net/configs/blink_node.json`

```json
{
  "cfg_version": 1,
  "sleep_interval": 60,
  "device_name": "blink_node",
  "influx_url": "https://influx.votre-serveur.local",
  "influx_token": "votre-token-influxdb",
  "influx_bucket": "sensors",
  "batt_low_threshold": 20,
  "batt_low_multiplier": 3
}
```

| Champ | Effet |
|---|---|
| `cfg_version` | Incrémenter pour pousser une nouvelle config vers les appareils |
| `sleep_interval` | Secondes entre les mesures (60 = 1 min) |
| `batt_low_threshold` | Pourcentage batterie en dessous duquel la pénalité s'active |
| `batt_low_multiplier` | L'intervalle de sommeil est multiplié par cette valeur si batterie faible (3 = 3× plus long) |

Protéger l'endpoint avec un Bearer token — le même token fourni lors du provisioning.

---

## Étape 5 — Flasher et provisionner

### Premier flash (USB, une seule fois)

Le flash USB est requis une seule fois pour initialiser le board. Vous flashez soit :
- **ce template tel quel** — pour tester le cycle complet (provisioning, OTA, deep sleep) avant d'ajouter votre code capteur
- **votre projet dérivé** — si vous avez déjà ajouté le code capteur à l'étape 2

Toutes les mises à jour suivantes se font par OTA via GitHub — plus besoin du câble USB.

```bash
# Compiler et flasher tout : bootloader, table de partitions, firmware
pio run -e feather_esp32c6 --target upload

# Ouvrir le moniteur série pour suivre les logs
pio device monitor -e feather_esp32c6
```

Si l'appareil ne répond pas, maintenir le bouton **BOOT** pendant le démarrage du flash.

### Provisioning par téléphone

Au premier démarrage (NVS vide), l'appareil crée un point d'accès WiFi :

1. Sur votre téléphone, se connecter à **Setup-XXYYZZ** (3 derniers octets de l'adresse MAC, sans mot de passe)
2. Ouvrir **http://192.168.4.1** dans le navigateur
3. Remplir le formulaire :
   - **Réseau WiFi** — sélectionner dans la liste déroulante ou saisir manuellement
   - **Mot de passe WiFi**
   - **URL GitHub Releases** — ex. `https://api.github.com/repos/VOTRE_UTILISATEUR/VOTRE_PROJET/releases/latest`
   - **URL Config** — ex. `https://votre-serveur.ddns.net/configs/blink_node.json`
   - **Token config** — le Bearer token protégeant votre endpoint de configuration
   - **Blink ms** — fréquence de clignotement LED pour la démo (ex. `500`)
4. Soumettre — l'appareil sauvegarde tout en NVS et redémarre en mode normal

---

## Mise à jour du firmware (OTA)

Pour pousser une nouvelle version vers tous les appareils déployés :

```bash
# Mettre à jour la version dans sdkconfig.defaults
# CONFIG_APP_PROJECT_VER="0.0.2"

git add sdkconfig.defaults src/   # + fichiers sources modifiés
git commit -m "Ajout de la fonctionnalité X"
git tag v0.0.2
git push origin main
git push origin v0.0.2
```

GitHub Actions compile `firmware.bin`, crée une release et attache le binaire. Au prochain réveil, chaque appareil :

1. Récupère `releases/latest` depuis l'API GitHub
2. Compare le tag (`0.0.2`) avec sa version embarquée (`0.0.1`)
3. Télécharge et flashe le nouveau binaire — le NeoPixel passe en magenta pendant le téléchargement
4. Redémarre avec le nouveau firmware
5. Confirme au bootloader que tout fonctionne (annule le rollback automatique)

Si le nouveau firmware plante au démarrage, le bootloader revient automatiquement à la version précédente.

---

## Réinitialisation d'usine

Pour effacer les données de provisioning et revenir en mode provisioning :

1. Appuyer sur RST **trois fois rapidement**
2. La LED rouge clignote rapidement (5 flashs) — vous avez **15 secondes pour annuler**
3. Appuyer sur RST une fois pendant le compte à rebours pour annuler (les credentials restent intacts)
4. Si vous ne faites rien, le NVS est effacé et l'appareil redémarre en mode provisioning

---

## Référence GPIO (Adafruit ESP32-C6 Feather)

| GPIO | Fonction |
|---|---|
| 9 | Données NeoPixel (WS2812B) — aussi broche de strapping BOOT |
| 20 | Alimentation NeoPixel (active HIGH) |
| 15 | LED rouge — retour visuel réinitialisation d'usine uniquement |
| 4 | ADC batterie (ADC1 CH4, diviseur de tension 2:1) |
| 2 | I2C SDA (STEMMA QT) |
| 3 | I2C SCL (STEMMA QT) |
