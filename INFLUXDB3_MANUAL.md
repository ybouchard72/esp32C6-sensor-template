# Manuel InfluxDB 3 Core — Instance locale (Mac mini)

> **Version vérifiée :** InfluxDB 3 Core 3.10.0 — Validé en session le 2026-07-10

---

## 1. Présentation de l'instance

| Élément | Valeur |
|---|---|
| Binaire serveur | `/opt/homebrew/bin/influxdb3` |
| Version | `InfluxDB 3 Core, 3.10.0` |
| CLI compatibilité | `/opt/homebrew/bin/influx` |
| Port HTTP principal | `127.0.0.1:8181` |
| Port récupération token | `127.0.0.1:8182` |
| Répertoire de données | `/Users/yanickbo/.influxdb3_data` |
| Node ID | `macmini` |
| Gestionnaire de processus | PM2 |

L'instance est une installation native InfluxDB 3 Core (pas InfluxDB 2.x). Toute la gestion se fait avec le CLI `influxdb3`. Les routes héritées de l'API v2 ne sont pas supportées.

---

## 2. Installation (référence)

```bash
# Serveur
brew install influxdb

# CLI compatibilité (optionnel, pour diagnostics)
brew install influxdb-cli

# Vérifier
which influxdb3 && influxdb3 --version
which influx && influx version
```

---

## 3. Démarrage du serveur

### 3.1 Commande complète (pour référence)

```bash
influxdb3 serve \
  --node-id macmini \
  --object-store file \
  --data-dir /Users/yanickbo/.influxdb3_data \
  --http-bind 127.0.0.1:8181 \
  --admin-token-recovery-http-bind 127.0.0.1:8182
```

### 3.2 Démarrage via PM2 (méthode utilisée)

```bash
pm2 start /opt/homebrew/opt/influxdb/bin/influxdb3 --name influxdb3 -- serve \
  --node-id macmini \
  --object-store file \
  --data-dir /Users/yanickbo/.influxdb3_data \
  --http-bind 127.0.0.1:8181 \
  --admin-token-recovery-http-bind 127.0.0.1:8182
```

---

## 4. Gestion PM2

```bash
pm2 list                          # état de tous les processus
pm2 show influxdb3                # détails du processus
pm2 logs influxdb3 --lines 1000  # consulter les logs
pm2 restart influxdb3             # redémarrer
pm2 stop influxdb3                # arrêter
pm2 delete influxdb3              # supprimer de PM2
pm2 save                          # sauvegarder la liste des processus (survie au reboot)
```

Vérifier que le serveur répond :

```bash
curl -I http://127.0.0.1:8181/api/v3
# 401 Unauthorized = serveur actif (token manquant, comportement normal)
```

Vérifier que le port est ouvert :

```bash
lsof -iTCP:8181 -sTCP:LISTEN -P -n
```

---

## 5. Tokens admin

### 5.1 Comportement

InfluxDB 3 Core ne propose qu'un seul type de token : **admin**. Un token admin a accès à toutes les ressources (`*:*:*`). Plusieurs tokens admin peuvent coexister avec des noms différents.

### 5.2 Créer un nouveau token

```bash
influxdb3 create token --admin \
  --name "_admin2" \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN" \
  --format text
```

> Le token n'est affiché qu'une seule fois à la création. Le noter immédiatement.

Avec une date d'expiration (optionnel) :

```bash
influxdb3 create token --admin \
  --name "_admin2" \
  --expiry 30d \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN" \
  --format text
```

### 5.3 Lister les tokens existants

```bash
influxdb3 show tokens --host http://127.0.0.1:8181 --token "$ADMIN_TOKEN"
```

### 5.4 Supprimer un token

```bash
influxdb3 delete token \
  --token-name "_admin" \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN" \
  -y
```

### 5.5 Token perdu — récupération

Si le token est perdu et que le serveur tourne avec `--admin-token-recovery-http-bind` :

```bash
influxdb3 create token --admin --regenerate \
  --host http://127.0.0.1:8182 \
  --format text
```

> Cette commande régénère un token via le port de récupération. Ce n'est pas la méthode normale pour créer un nouveau token.

---

## 6. Rotation de token (procédure complète)

La rotation se fait en trois étapes : créer d'abord, valider, puis supprimer l'ancien.

### Étape 1 — Créer le nouveau token

```bash
export ADMIN_TOKEN="token_actuel"

influxdb3 create token --admin \
  --name "_admin2" \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN" \
  --format text
```

Copier le nouveau token affiché.

### Étape 2 — Mettre à jour la configuration du capteur

Modifier le champ `influx_token` dans `blink_node.json` avec le nouveau token, puis reprovisionner le capteur.

### Étape 3 — Valider que le capteur écrit correctement

```bash
influxdb3 query --database sensors \
  --host http://127.0.0.1:8181 \
  --token "$NEW_TOKEN" \
  "SELECT * FROM blink_node ORDER BY time DESC LIMIT 5"
```

### Étape 4 — Supprimer l'ancien token

Une fois la validation confirmée :

```bash
influxdb3 delete token \
  --token-name "_admin" \
  --host http://127.0.0.1:8181 \
  --token "$NEW_TOKEN" \
  -y
```

### Historique des rotations

| Date | Ancien token | Nouveau token | Statut |
|---|---|---|---|
| 2026-07-10 | `_admin` (id: 0) | `_admin2` | En attente de validation capteur |

---

## 7. Base de données

Le firmware envoie vers la base nommée `sensors`.

```bash
# Créer
influxdb3 create database sensors \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN"

# Lister
influxdb3 show databases \
  --host http://127.0.0.1:8181 \
  --token "$ADMIN_TOKEN"
```

---

## 8. Projet ESP32 — Configuration

### 8.1 Route d'écriture

Le firmware construit l'URL suivante pour envoyer les données :

```
POST {influx_url}/api/v3/write_lp?database={influx_bucket}&precision=second
```

Exemple : `POST http://tourignybouchard.ddns.net:8181/api/v3/write_lp?database=sensors&precision=second`

### 8.2 Règles importantes

- `influx_url` = URL de base **sans** chemin : `http://tourignybouchard.ddns.net:8181`
- `influx_bucket` = nom de la base : `sensors`
- `influx_token` = token admin valide
- Ne pas inclure `/api/v3/write_lp` dans `influx_url` (le firmware l'ajoute lui-même)

### 8.3 Fichier de configuration (`blink_node.json`)

```json
{
  "cfg_version": 1,
  "sleep_interval": 60,
  "device_name": "blink_node",
  "influx_url": "http://tourignybouchard.ddns.net:8181",
  "influx_token": "YOUR_INFLUX_TOKEN",
  "influx_bucket": "sensors",
  "batt_low_threshold": 20,
  "batt_low_multiplier": 3,
  "blink_ms": 500
}
```

---

## 9. Diagnostics

### `401 Unauthorized`
- Token manquant ou incorrect
- Token expiré
- `influx_url` mal configuré dans le firmware

### `404 Not Found` sur `/api/v3/authorizations`
Cette route n'existe pas dans InfluxDB 3 Core. Utiliser exclusivement le CLI `influxdb3`.

### Aucune donnée dans la base
1. Vérifier que PM2 tourne : `pm2 list`
2. Vérifier le port : `lsof -iTCP:8181 -sTCP:LISTEN -P -n`
3. Vérifier les logs : `pm2 logs influxdb3 --lines 100`
4. Tester manuellement avec `curl`

### Test d'écriture manuel

```bash
curl -X POST "http://127.0.0.1:8181/api/v3/write_lp?database=sensors&precision=second" \
  -H "Authorization: Bearer $ADMIN_TOKEN" \
  -H "Content-Type: text/plain" \
  --data-raw "blink_node,device=test voltage=3.7,rssi=-65 $(date +%s)"
```

---

## 10. Référence rapide des commandes

```bash
# Vérifier le serveur
curl -I http://127.0.0.1:8181/api/v3

# Lister bases et tokens
influxdb3 show databases --host http://127.0.0.1:8181 --token "$ADMIN_TOKEN"
influxdb3 show tokens    --host http://127.0.0.1:8181 --token "$ADMIN_TOKEN"

# Créer un token
influxdb3 create token --admin --name "_admin2" \
  --host http://127.0.0.1:8181 --token "$ADMIN_TOKEN" --format text

# Supprimer un token
influxdb3 delete token --token-name "_admin" \
  --host http://127.0.0.1:8181 --token "$ADMIN_TOKEN" -y

# Récupérer un token perdu (port 8182)
influxdb3 create token --admin --regenerate \
  --host http://127.0.0.1:8182 --format text

# PM2
pm2 list
pm2 restart influxdb3
pm2 logs influxdb3 --lines 100
pm2 save
```
