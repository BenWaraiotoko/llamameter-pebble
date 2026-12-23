# Fiche de l'appstore Pebble

Publiée le 23 décembre 2026 : https://apps.repebble.com/2488f33cb90f4f71a779c849

Saisie dans le [Developer Dashboard](https://developer.repebble.com/dashboard), bouton **New**. `pebble publish` aurait publié cette première version en « Listed », visible de tous.

| Champ | Valeur |
|---|---|
| Fichier | `build/LlamaMeter-store.pbw` (voir ci-dessous) |
| Version Number | 2.1.0 (lu dans le fichier) |
| App Name | LlamaMeter |
| Category | Tools & Utilities |
| Small Icon | `store/icon_80.png` |
| Large Icon | `store/icon_144.png` |
| Screenshots (emery) | `store/quotas-en.png`, `requests-en.png`, `models-en.png`, `credits-en.png`, `quotas-fr.png` |
| Website URL | https://benwaraiotoko.dev |
| Source Code URL | https://github.com/BenWaraiotoko/llamameter-pebble |
| Banner, Companion app | vides |
| App visibility | **Listed** (« Unlisted » à la publication) |

Les captures montrent des données fictives.

`pebble build` ajoute au paquet un fichier de débogage qui contient le code source du JS et des chemins du Mac. L'app n'en a pas besoin ; à retirer avant tout dépôt :

```bash
pebble build && cp build/LlamaMeter-pebbleT2.pbw build/LlamaMeter-store.pbw && zip -d build/LlamaMeter-store.pbw pebble-js-app.js.map
```

## Release Notes

First public release.

## Description

Texte brut, sans mise en forme.

```text
Your Ollama Cloud usage, on your wrist.

- Session and weekly limits, with the time they reset
- Or your included credits, if your plan uses them, and any purchased credits
- Requests per day over the last week
- Share of each model over 7 and 30 days
- Your usage right in the watch's app menu, as of the last time you opened the app
- The last reading stays available offline

Up and Down switch screens, Select refreshes.

SETUP
Create an API key on ollama.com, in Settings > Keys, then paste it into LlamaMeter's settings in the Pebble app. Use a key just for your watch, so you can revoke it at any time.

YOUR API KEY
It stays on your phone, in the Pebble app's data. This is not the system's secure keychain. It is only sent to ollama.com, never to the watch or to the developer. The app has no server, no ads and no tracking.

Requires a Pebble Time 2 and an Ollama account. Available in English and French. Not tested on Android yet.

Feedback and bugs: https://github.com/BenWaraiotoko/llamameter-pebble/issues

LlamaMeter is an independent project. It is not affiliated with, endorsed or sponsored by Ollama.

---

Ta consommation Ollama Cloud, au poignet.

Limites de session et de semaine ou crédits inclus, requêtes par jour, part de chaque modèle sur 7 et 30 jours. Crée une clé API sur ollama.com, dans Settings > Keys, puis colle-la dans les réglages de LlamaMeter, dans l'app Pebble. La clé reste sur ton téléphone, hors du trousseau sécurisé du système, et n'est envoyée qu'à ollama.com.

Pas encore testée sur Android. Retours et bugs bienvenus sur GitHub, en français ou en anglais.

LlamaMeter est un projet indépendant, ni affilié à Ollama, ni approuvé ou sponsorisé par Ollama.
```
