# Provisioning — blink_depot

Connecte-toi au réseau WiFi **Setup-XXYYZZ** (sans mot de passe), puis ouvre **http://192.168.4.1**.

---

| Champ | Valeur |
|---|---|
| **Réseau WiFi** | _(sélectionner dans la liste)_ |
| **Mot de passe WiFi** | _(ton mot de passe)_ |
| **URL GitHub Releases** | `https://api.github.com/repos/ybouchard72/blink_depot/releases/latest` |
| **URL Config** | `https://tourignybouchard.ddns.net/iot/blink_node.json` |
| **Token config** | _(ton Bearer token serveur)_ |

---

Après **Soumettre** : le board se connecte au WiFi, télécharge la config, vérifie l'OTA, puis entre en deep sleep.
