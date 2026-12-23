# LlamaMeter pour Pebble Time 2

Quotas et crédits [Ollama Cloud](https://ollama.com) au poignet. Version montre de [LlamaMeter iOS](https://github.com/BenWaraiotoko/llamameter-ios).

| Quotas | Crédits | Menu de la montre |
|---|---|---|
| ![Session et semaine](docs/screenshots/quotas.png) | ![Crédits](docs/screenshots/credits.png) | ![Sous-titre du menu](docs/screenshots/menu.png) |

- **Select** (bouton du milieu) actualise. L'app actualise aussi à l'ouverture.
- Hors ligne, la dernière mesure reste affichée avec son heure.
- Un quota dont l'heure de réinitialisation est passée affiche « – » au lieu d'une ancienne valeur.
- Le sous-titre du menu date de la dernière ouverture de l'app et disparaît à la réinitialisation du quota.

## Installer sur la montre

1. Dans l'app Pebble de l'iPhone, connecte-toi à ton compte Pebble, puis **Devices → ⋯ → Dev Connection**.
2. Sur le Mac, avec le même compte :

   ```bash
   pebble login
   ```

   ```bash
   pebble build && pebble install --cloudpebble
   ```

3. Accepte l'accès Internet à `ollama.com` si l'app Pebble le demande. Sans lui, la montre affiche « Hors ligne ».
4. Crée une clé réservée à la montre dans [Settings → Keys](https://ollama.com/settings/keys), puis colle-la dans les réglages de LlamaMeter, dans l'app Pebble.

Désactive ensuite **Dev Connection**, qui consomme de la batterie.

## Clé API

- Elle est stockée sur l'iPhone, dans les données de l'app Pebble. Ce n'est **pas** le trousseau iOS : utilise une clé dédiée, révocable.
- Elle n'est jamais envoyée à la montre ni réaffichée dans les réglages.
- `package.json` n'autorise le réseau que vers `ollama.com`.
- Ne saisis pas ta vraie clé dans l'émulateur : l'outil `pebble` l'écrit dans le terminal.

## Développement

```
src/pkjs/   JS exécuté par l'app Pebble de l'iPhone
  index.js      événements, limite d'un appel toutes les 6 s
  client.js     GET /api/balance
  usage.js      lecture et validation de la réponse, message pour la montre
  settings.js   clé API
  config.js     page de réglages embarquée
src/c/      app de la montre
  main.c        affichage et échanges avec l'iPhone
  usage.c       dernière mesure, formats, sous-titre du menu
```

Prérequis : Node.js, `brew install libpng`, puis l'outil Pebble, qui demande Python 3.10 à 3.13 :

```bash
uv tool install --python 3.13 pebble-tool
```

```bash
pebble sdk install latest
```

Tests et émulateur :

```bash
npm test
```

```bash
pebble build && pebble install --emulator emery
```

Les statuts et les types d'abonnement sont définis en double, dans `src/pkjs/usage.js` et `src/c/usage.h` : ils doivent rester identiques.
