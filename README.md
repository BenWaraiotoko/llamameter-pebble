# LlamaMeter pour Pebble Time 2

<img src="store/icon_144.png" width="96" alt="Logo LlamaMeter">

Quotas, crédits et requêtes [Ollama Cloud](https://ollama.com) au poignet. Version montre de mon app iOS LlamaMeter.

**[Installer depuis l'appstore Pebble](https://apps.repebble.com/2488f33cb90f4f71a779c849)**

| Quotas | Requêtes | Modèles |
|---|---|---|
| ![Session et semaine](docs/screenshots/quotas.png) | ![Requêtes par jour](docs/screenshots/requetes.png) | ![Part de chaque modèle](docs/screenshots/modeles.png) |

| Abonnement à crédits | Menu de la montre |
|---|---|
| ![Crédits](docs/screenshots/credits.png) | ![Sous-titre du menu](docs/screenshots/menu.png) |

- **Haut** et **Bas** changent d'écran : quotas, requêtes par jour, modèles sur 7 jours, modèles sur 30 jours.
- **Select** (bouton du milieu) actualise. L'app actualise aussi à l'ouverture.
- Les jours sont des jours UTC, comme dans l'API. Comme sur iOS, « 7 jours » désigne les 7 derniers jours et le jour en cours, plus sombre dans le graphique car incomplet.
- L'app est en français si la montre ou le téléphone l'est, en anglais sinon. Le réglage **Langue** permet d'imposer l'une ou l'autre.
- Au-delà de 5 modèles, les moins utilisés sont réunis dans « Autres ».
- Hors ligne, la dernière mesure reste affichée avec son heure.
- Un quota dont l'heure de réinitialisation est passée affiche « – » au lieu d'une ancienne valeur.
- Le sous-titre du menu date de la dernière ouverture de l'app et disparaît à la réinitialisation du quota.

## Installer sur la montre

1. Ouvre [la page de LlamaMeter](https://apps.repebble.com/2488f33cb90f4f71a779c849) sur ton téléphone et ajoute l'app. Il faut une Pebble Time 2. L'app n'a pas encore été testée avec un téléphone Android.
2. Accepte l'accès Internet à `ollama.com` si l'app Pebble le demande. Sans lui, la montre affiche « Hors ligne ».
3. Crée une clé réservée à la montre dans [Settings → Keys](https://ollama.com/settings/keys), puis colle-la dans les réglages de LlamaMeter, dans l'app Pebble.

### Depuis le code source

1. Dans l'app Pebble de l'iPhone, connecte-toi à ton compte Pebble, puis **Devices → ⋯ → Dev Connection**.
2. Sur le Mac, avec le même compte :

   ```bash
   pebble login
   ```

   ```bash
   pebble build && pebble install --cloudpebble
   ```

Désactive ensuite **Dev Connection**, qui consomme de la batterie.

Avec cette méthode, le logo et la capture affichés par l'app Pebble de l'iPhone sont embarqués à la compilation (`wscript`). Il faut l'app Pebble 2.2 ou plus récente ; les précédentes montrent une icône générique.

## Clé API

- Elle est stockée sur le téléphone, dans les données de l'app Pebble. Ce n'est **pas** le trousseau iOS : utilise une clé dédiée, révocable.
- Elle n'est jamais envoyée à la montre ni réaffichée dans les réglages.
- `package.json` n'autorise le réseau que vers `ollama.com`.
- Ne saisis pas ta vraie clé dans l'émulateur : l'outil `pebble` l'écrit dans le terminal.

## Publier

L'app est sur l'appstore Pebble en « Listed ». Le contenu de la fiche est dans [store/listing.md](store/listing.md). Pour une mise à jour, change la version dans `package.json`, puis **New Release** dans le Developer Dashboard.

## Développement

```
src/pkjs/   JS exécuté par l'app Pebble de l'iPhone
  index.js      événements, au plus une actualisation (deux appels) toutes les 12 s
  client.js     GET /api/balance, puis /api/usage
  usage.js      quotas et crédits : lecture, validation, message pour la montre
  activity.js   requêtes par jour et par modèle : idem
  settings.js   clé API et langue
  config.js     page de réglages embarquée, dans les deux langues
src/c/      app de la montre
  main.c        écrans, boutons et échanges avec l'iPhone
  usage.c       quotas et crédits : dernière mesure, formats, sous-titre du menu
  activity.c    requêtes : dernière mesure, graphique et modèles
  ui.c          langue et texte
store/      fiche, icônes et captures pour l'appstore Pebble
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

Chaque texte de la montre s'écrit `TR("anglais", "français")` ; ceux des réglages sont au début de `config.js`.

Définis en double, à garder identiques :

- les statuts et les types d'abonnement, dans `src/pkjs/usage.js` et `src/c/usage.h` ;
- le nombre de jours, le nombre de modèles et la taille des noms, dans `src/pkjs/activity.js` et `src/c/activity.h`.

## Licence

[MIT](LICENSE).

LlamaMeter est un projet indépendant, ni affilié à Ollama, ni approuvé ou sponsorisé par Ollama.
