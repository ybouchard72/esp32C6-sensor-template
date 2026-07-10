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

## Par où commencer ?

Selon l'état de votre board :

| Situation | Point d'entrée |
|---|---|
| Board neuf, jamais flashé | Étapes 1 → 5 dans l'ordre, puis [Provisioning](#provisioning-par-téléphone) |
| Board déjà flashé avec ce template, NVS vide | Directement → [Provisioning](#provisioning-par-téléphone) |
| Board déjà flashé et provisionné | Directement → [Publier une mise à jour](#publier-une-mise-à-jour-ota) |

---

## Exemple concret — Nœud Blink

Pour rendre cela concret, le tutoriel ci-dessous construit un **Nœud Blink** : un appareil qui fait clignoter sa LED à une fréquence configurable, rapporte cette fréquence et le niveau de batterie vers InfluxDB, et met à jour son propre firmware automatiquement. C'est trivial comme capteur, mais il exerce toutes les fonctionnalités du template.

---

## Prérequis

- [VS Code](https://code.visualstudio.com) avec l'extension **PlatformIO IDE** (chercher "PlatformIO IDE" dans le panneau Extensions de VS Code)
- Une carte ESP32-C6 (référence : Adafruit ESP32-C6 Feather STEMMA QT)
- Un compte GitHub (pour les releases OTA)
- Un serveur accessible en HTTPS pour les fichiers de config (un serveur maison avec DDNS fonctionne très bien)
- Une instance InfluxDB 3 Core

### Installation du GitHub CLI (`gh`)

Le GitHub CLI permet de créer et cloner votre projet en une seule commande.

**macOS**
```bash
brew install gh
```

**Linux (Debian / Ubuntu)**
```bash
sudo apt update
sudo apt install gh
```

**Linux (Fedora / RHEL)**
```bash
sudo dnf install gh
```

**Windows**
```bash
winget install GitHub.cli
```

**Authentification (une seule fois, toutes plateformes)**
```bash
gh auth login
```

Suivre les instructions à l'écran — choisir **GitHub.com**, **HTTPS**, et s'authentifier via le navigateur.

---

## Étape 1 — Créer votre projet depuis le template

```bash
gh repo create VOTRE_PROJET \
  --template ybouchard72/esp32C6-sensor-template \
  --public \
  --clone

cd VOTRE_PROJET
```

Cette commande crée le repo sur GitHub depuis le template et le clone localement en une seule opération.

---

## Étape 2 — Configurer le projet

> **Ce template supporte exclusivement l'ESP32-C6.** Le board de référence est l'Adafruit ESP32-C6 Feather STEMMA QT. D'autres familles (C3, S3, ESP32 original) sont en principe possibles mais nécessitent des adaptations non documentées ici — responsabilité de l'utilisateur.

### Version initiale du firmware

Définir la version initiale dans `sdkconfig.defaults` :

```
CONFIG_APP_PROJECT_VER="0.0.1"
```

Cette valeur est utilisée lors du premier flash USB. Pour toutes les mises à jour suivantes, GitHub Actions la remplace automatiquement depuis le tag git — vous n'avez pas besoin de la modifier manuellement.

### Si vous utilisez un autre board ESP32-C6

`platformio.ini` et `sdkconfig.defaults` sont préconfigurés pour l'Adafruit ESP32-C6 Feather (4MB flash). Pour un autre board ESP32-C6, les adaptations suivantes sont à votre charge :

**`platformio.ini`**

| Paramètre | Valeur actuelle | Quand changer |
|---|---|---|
| `board` | `esp32-c6-devkitc-1` | Identifiant PlatformIO de votre board (`pio boards \| grep esp32c6`) |
| `board_build.flash_size` | `4MB` | Si flash différente |
| `board_upload.flash_size` | `4MB` | Si flash différente |

**`sdkconfig.defaults`** — modifier via menuconfig uniquement, ne pas éditer à la main :

```bash
pio run -e feather_esp32c6 --target menuconfig
```

| Option | Valeur actuelle | Quand changer |
|---|---|---|
| `CONFIG_ESPTOOLPY_FLASHSIZE` | `4MB` | Si flash différente |
| `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` | `y` | Désactiver si board sans USB-JTAG natif (remplacer par UART) |
| `CONFIG_SENSOR_BATT_ADC_CHANNEL` | `4` | Si GPIO ADC batterie différent |
| `CONFIG_SENSOR_BATT_DIVIDER_RATIO` | `200` | Si ratio diviseur de tension différent (valeur × 100) |

**Code source** — certaines valeurs sont hardcodées et nécessitent une modification directe :

| Fichier | Constante | Valeur actuelle | Rôle |
|---|---|---|---|
| `src/led_indicator/led_indicator.c` | `NEOPIXEL_GPIO` | `9` | GPIO données NeoPixel |
| `src/led_indicator/led_indicator.c` | `NEOPIXEL_POWER_GPIO` | `20` | GPIO alimentation NeoPixel |
| `src/main.c` | `RED_LED_GPIO` | `15` | GPIO LED rouge (factory reset) |

---

## Étape 3 — Ajouter le code capteur

Ouvrir `src/main.c`, trouver le bloc TODO vers le bas et le remplacer.

**Deux APIs de configuration sont disponibles :**

- `config_get()` — retourne un pointeur `const app_config_t *` vers les champs reconnus par le template (`device_name`, `influx_url`, `sleep_interval`, etc.). Accès direct et typé : une faute de frappe est une erreur de compilation.
- `config_get_int()` / `config_get_str()` — pour vos champs **projet-spécifiques** uniquement (ex. `blink_ms`). Aucune modification de `config_manager.c` requise.

Pour l'exemple du Nœud Blink :

```c
// Lire la batterie
battery_monitor_init();
int batt_pct = battery_monitor_get_percent();

// Accéder aux champs du template via la struct typée
const app_config_t *cfg = config_get();

// Accéder aux champs projet-spécifiques via l'API JSON libre
uint32_t blink_ms = (uint32_t)config_get_int("blink_ms", 500);

// Construire la ligne InfluxDB et l'envoyer
char line[128];
snprintf(line, sizeof(line),
    "blink,device=%s blink_ms=%u,battery_pct=%d",
    cfg->device_name[0] ? cfg->device_name : "blink_node",
    (unsigned)blink_ms, batt_pct);
influx_client_post_line(line);

// Pour un vrai capteur (ex. BME280 sur STEMMA QT), remplacer le bloc ci-dessus par :
// bme280_data_t data;
// bme280_read(&data);
// char line[256];
// snprintf(line, sizeof(line),
//     "environment,device=%s temp=%.2f,humidity=%.2f,pressure=%.1f,battery_pct=%d",
//     cfg->device_name[0] ? cfg->device_name : "sensor",
//     data.temperature, data.humidity, data.pressure,
//     battery_monitor_get_percent());
// influx_client_post_line(line);
```

---

## Étape 4 — Définir et héberger la configuration distante

À chaque réveil, le device télécharge un fichier JSON depuis votre serveur et met à jour ses paramètres si la version a changé. C'est le mécanisme qui vous permet de **modifier les préférences de votre projet sans reflasher le firmware** — vous changez le fichier JSON sur votre serveur, l'appareil l'applique au prochain réveil.

**Avant de créer ce fichier, posez-vous la question : qu'est-ce que vous pourriez vouloir ajuster après déploiement, sans brancher de câble?**

Par exemple :
- La fréquence de mesure (`sleep_interval`)
- Les seuils et multiplicateurs batterie
- Les coordonnées InfluxDB (URL, token, bucket)
- Tout paramètre spécifique à votre capteur — pour le Nœud Blink, c'est `blink_ms` (la fréquence de clignotement). Pour un vrai projet, ce seraient des seuils d'alerte, des facteurs de calibration, etc.

Ces paramètres vont dans le fichier JSON. Tout ce qui n'a pas besoin de changer après déploiement reste dans le code.

Héberger un fichier JSON par appareil, accessible via HTTPS :

**Exemple d'URL :** `https://votre-serveur.ddns.net/configs/blink_node.json`

```json
{
  "cfg_version": 1,
  "sleep_interval": 60,
  "device_name": "blink_node",
  "influx_url": "http://votre-serveur.ddns.net:8181",
  "influx_token": "votre-token-capteurs",
  "influx_bucket": "sensors",
  "batt_low_threshold": 20,
  "batt_low_multiplier": 3,
  "blink_ms": 500
}
```

> **Deux tokens InfluxDB 3 — stratégie recommandée :**
> - **Token admin** (`_admin`) — réservé aux opérations de gestion sur le serveur : créer/supprimer des tokens, gérer les bases de données. Ne jamais le mettre dans un fichier de config de capteur.
> - **Token capteurs** (`_admin2` ou équivalent) — partagé par tous les boards de projet. C'est ce token qui va dans `influx_token`. En cas de compromission, on crée un nouveau token capteurs, on met à jour les fichiers de config, et on supprime l'ancien — sans toucher au token admin. Voir le Manuel InfluxDB 3 pour la procédure de rotation complète.

| Champ | Type | Effet |
|---|---|---|
| `cfg_version` | entier | Incrémenter pour pousser une nouvelle config — le device met à jour ses paramètres uniquement si cette valeur a changé |
| `sleep_interval` | entier | Secondes entre les mesures (60 = 1 min) |
| `device_name` | texte | Nom du device — utilisé comme tag dans InfluxDB |
| `influx_url` | texte | URL de base de votre instance InfluxDB 3 Core — format `http://votre-serveur.ddns.net:8181` (port 8181, sans chemin — le firmware ajoute `/api/v3/write_lp` lui-même) |
| `influx_token` | texte | Token **capteurs** dédié (pas le token admin) — partagé par tous les boards du projet |
| `influx_bucket` | texte | Nom de la base de données InfluxDB 3 (ex. `sensors`) |
| `batt_low_threshold` | entier | Pourcentage batterie en dessous duquel la pénalité s'active |
| `batt_low_multiplier` | entier | L'intervalle de sommeil est multiplié par cette valeur si batterie faible (3 = 3× plus long) |
| `blink_ms` | entier | **Démo Blink uniquement** — fréquence de clignotement LED. Remplacer par vos propres paramètres pour un vrai capteur |

> **Champs du template vs champs projet :** Les champs `cfg_version`, `sleep_interval`, `device_name`, `influx_url`, `influx_token`, `influx_bucket`, `batt_low_threshold` et `batt_low_multiplier` sont des champs reconnus par le template — **ne pas les renommer**. Le firmware les cherche par ce nom exact et y accède via `config_get()`. Tous les autres champs que vous ajoutez (comme `blink_ms`) sont vos champs projet-spécifiques, accessibles via `config_get_int()` / `config_get_str()`.

**Protection par token**

Choisir une chaîne quelconque comme token (ex. `mon-token-secret-123`). Configurer votre serveur web pour exiger ce token dans le header HTTP `Authorization: Bearer <token>`. Cette même valeur sera saisie lors du provisioning.

> Avoir à portée de main l'URL du fichier JSON et le token — ils seront saisis pendant le provisioning, après le premier flash.

---

## Étape 5 — Premier flash (USB, une seule fois)

Le flash USB est requis une seule fois pour initialiser le board. Toutes les mises à jour suivantes se font par OTA via GitHub — plus besoin du câble USB.

1. Ouvrir le dossier `VOTRE_PROJET/` dans VS Code (**Fichier → Ouvrir le dossier**)
2. Connecter le board via USB
3. Dans la barre d'état PlatformIO en bas de VS Code, cliquer sur **→** (Upload) — compile et flashe en une seule étape
4. Une fois le flash terminé, cliquer sur **🔌** (Monitor) pour ouvrir le moniteur série et suivre les logs

> Les commandes `pio` mentionnées dans ce document (ex. `menuconfig`) s'exécutent dans le terminal intégré de VS Code (**Terminal → New Terminal**), où `pio` est automatiquement disponible.

Si l'appareil ne répond pas pendant le flash, maintenir le bouton **BOOT** et réessayer.

---

## Provisioning par téléphone

Au premier démarrage (NVS vide), l'appareil crée automatiquement un point d'accès WiFi. C'est également le cas après une réinitialisation d'usine.

**Avant de commencer :** avoir à portée de main l'URL du fichier config et le token configurés à l'Étape 4.

1. Sur votre téléphone, se connecter à **Setup-XXYYZZ** (3 derniers octets de l'adresse MAC, sans mot de passe)
2. Ouvrir **http://192.168.4.1** dans le navigateur
3. Remplir le formulaire :
   - **Réseau WiFi** — sélectionner dans la liste déroulante ou saisir manuellement
   - **Mot de passe WiFi**
   - **URL GitHub Releases** — `https://api.github.com/repos/VOTRE_UTILISATEUR/VOTRE_PROJET/releases/latest`  
     (remplacer `VOTRE_UTILISATEUR` par votre nom d'utilisateur GitHub et `VOTRE_PROJET` par le nom utilisé à l'Étape 1)
   - **URL Config** — l'URL du fichier JSON hébergé à l'Étape 4
   - **Token config** — le Bearer token défini à l'Étape 4
4. Soumettre — l'appareil sauvegarde les credentials en NVS et démarre en mode normal

**Ce qui se passe après Soumettre :** le point d'accès se ferme, l'appareil se connecte au WiFi, récupère la config distante, vérifie s'il y a une mise à jour OTA (aucune pour l'instant — aucune release GitHub n'existe encore à ce stade), exécute le cycle capteur, puis entre en deep sleep.

---

## Publier une mise à jour (OTA)

> Le fichier `.github/workflows/release.yml` est déjà inclus dans le template — aucune configuration requise. Quand vous poussez un tag `vX.Y.Z`, GitHub compile automatiquement le firmware, injecte la version depuis le tag, et publie une Release avec `firmware.bin` en pièce jointe. Le device le détecte et se met à jour au prochain réveil.

Votre board roule la version `0.0.1`. Voici exactement quoi faire pour lui envoyer une nouvelle version sans câble.

**1. Modifier le code dans `src/`**

**2. Commiter, tagger et pousser**

Si vous n'avez pas ajouté de nouveaux fichiers :
```bash
git commit -am "Description de la modification"
git tag v0.0.2
git push origin main
git push origin v0.0.2
```

Si vous avez ajouté de nouveaux fichiers :
```bash
git add src/mon_nouveau_fichier.c
git commit -am "Description de la modification"
git tag v0.0.2
git push origin main
git push origin v0.0.2
```

**3. Ce qui se passe ensuite — automatiquement**

- GitHub compile le firmware et publie la release `v0.0.2`
- Au prochain réveil, le board détecte la nouvelle version
- Le NeoPixel passe en magenta pendant le téléchargement
- Le board redémarre avec le nouveau firmware
- Si le nouveau firmware plante, le bootloader revient automatiquement à la version précédente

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
