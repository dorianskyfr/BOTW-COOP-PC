# Lanceur Windows

`BOTW-Seamless-Coop.exe` installe, met à jour, répare et lance le mod. Il demande Windows 10 ou 11 en 64 bits, et rien
d'autre : .NET Framework 4.8 fait partie de Windows. Il ne contient aucun fichier du jeu et n'en télécharge aucun.

Son apparence reprend celle du lanceur de la version Switch (`Ui.cs`, licence MIT, même auteur).

## Pour jouer

Voir le [guide de démarrage](GUIDE_DEMARRAGE.md), puis [Multijoueur](MULTIJOUEUR.md), [Sauvegardes](SAUVEGARDES.md) et
[Mises à jour](MISES_A_JOUR.md). Le lanceur installe tout depuis les fichiers du joueur : il télécharge le moteur Savage Wind
chez son auteur, prépare le jeu, puis pose le mod.

### Difficulté

Elle se choisit à la création d'une aventure et vaut pour tous les joueurs. Le choix n'apparaît que si votre jeu préparé contient les deux DLC, nécessaires au mode Expert. Au premier lancement, la partie commence directement dans le mode choisi, chez l'hôte et chez les invités. Ensuite, l'écran titre s'ouvre dans ce mode et « Continuer » reprend la partie. Si l'écran titre est dans l'autre mode, le jeu demande « Voulez-vous jouer en mode expert ? » : répondez « OK ». Une aventure déjà commencée garde la difficulté de sa sauvegarde.

### Avertissement SmartScreen

Les programmes ne portent pas de signature de code payante. Windows peut donc afficher « Windows a protégé votre
ordinateur ». Comparez d'abord la somme du fichier avec `SHA256SUMS.txt` (`Get-FileHash fichier`). Ne désactivez ni
Windows Defender, ni SmartScreen.

## Où sont les fichiers

| Quoi | Où |
|---|---|
| Mod | `<Savage Wind>\BOTW-Seamless-Coop` |
| Réglages du jeu en co-op, anciens profils des bêtas 1 et 2 | `<Savage Wind>\BOTW-Seamless-Coop\play` |
| Aventures (monde et personnages, chez l'hôte) | `Adventures\` dans les données du lanceur |
| Journaux des dernières parties (dix au plus, 200 Mio en tout) | `<Savage Wind>\BOTW-Seamless-Coop\play\logs` |
| Réglages, journaux, copies de profil | `%LOCALAPPDATA%\BOTW-Seamless-Coop`, ou `data\` à côté de l'EXE en portable |

Savage Wind lui-même et un éventuel dossier `Co-op` d'origine ne sont jamais modifiés. Une mise à jour, une réparation
ou un retour en arrière garde `play`.

## Mises à jour

- Le lanceur lit les versions publiées sur la page GitHub du projet. Canaux : **Stable**, **Bêta** (au départ), **Développement**.
- Il se remplace lui-même au même endroit, grâce à une copie de l'ancien lanceur qui surveille le nouveau pendant 45 s.
- `release.json` décrit chaque fichier (taille, SHA-256). Il est signé en ECDSA P-256 ; la clé publique est dans
  l'EXE. Une version non signée, ou un fichier différent, est refusé. Aucun script reçu n'est exécuté.
- L'installation se fait dans un dossier temporaire, puis par échange. Si elle est interrompue, l'ancienne version
  revient au prochain démarrage. La version précédente reste disponible dans **Maintenance**.
- Rien ne s'installe quand le jeu est ouvert.

## Réseau

- Chaque jeu ne parle qu'à son propre lanceur, sur ce PC. Les lanceurs se parlent en UDP, par une liaison chiffrée (ECDH P-256,
  AES-256-GCM, clé tirée du code de session).
- Un [serveur de rendez-vous](RENDEZVOUS.md) les présente l'un à l'autre, puis relaie si le chemin direct échoue. Il ne voit
  que des paquets chiffrés. Son adresse vient du manifeste signé.
- La connexion directe ne marche pas derrière toutes les box.

## Construire

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File seamless-launcher\build.ps1 -Test
powershell -NoProfile -ExecutionPolicy Bypass -File seamless-launcher\build.ps1 -Package -KeyFile <clé privée>
```

Le compilateur vient de nuget.org, avec version et SHA-256 fixés ; aucun SDK n'est nécessaire. `-Package` demande un
mod déjà compilé (`Co-op/build_coop.sh`). Résultats dans `build\launcher-dist` : EXE, installateur, ZIP portable, paquet
du mod, `release.json` et sa signature, `SHA256SUMS.txt`. `-Rendezvous hôte:port` ajoute l'adresse du serveur au manifeste signé ; avec `-KeyFile`, il est obligatoire.

**Publier** (seulement avec l'accord du responsable) : une version GitHub nommée `v<version>`, avec tous ces fichiers.
La clé privée (`new-release-key.ps1`) reste hors du dépôt. Sans elle, les lanceurs déjà installés refuseront
les versions suivantes : gardez-en une copie sûre.

## Commandes d'essai

`BOTW-Seamless-Coop.exe --cli status|find|check|install|verify|repair|rollback|prepare|play|test|diagnose|backup|restore --file F|uninstall|report|new-adventure --name N|adventures|host --adventure ID|join --code C|update-launcher`
fait les mêmes actions sans fenêtre. `--selftest DOSSIER` ouvre la fenêtre et photographie chaque page.
