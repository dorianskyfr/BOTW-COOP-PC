# Lanceur Windows

`BOTW-Seamless-Coop.exe` installe, met à jour, répare et lance le mod. Il demande Windows 10 ou 11 en 64 bits, et rien
d'autre : .NET Framework 4.8 fait partie de Windows. Il ne contient aucun fichier du jeu et n'en télécharge aucun.

Son apparence reprend celle du lanceur de la version Switch (`Ui.cs`, licence MIT, même auteur).

## Pour jouer

1. Ouvrez `BOTW-Seamless-Coop-Setup.exe`, ou décompressez l'archive portable où vous voulez.
2. Dans **Paramètres**, indiquez le dossier de Savage Wind (bouton *Détecter* ou *Parcourir*). Savage Wind doit déjà
   avoir préparé votre propre copie du jeu.
3. Cliquez sur **Jouer**. La première fois, le mod se prépare à partir de vos fichiers (38 s sur le PC d'essai).

**Héberger** : page Multijoueur, *J'héberge*, puis *Copier le code de session* et envoyez-le à vos amis.
**Rejoindre** : *Je rejoins un ami*, collez le code ou tapez `adresse:port` et le mot de passe, puis Jouer.

Le mode Normal ou Expert se choisit dans le menu titre du jeu : tout le monde doit prendre le même.

### Avertissement SmartScreen

Les programmes ne portent pas de signature de code payante. Windows peut donc afficher « Windows a protégé votre
ordinateur ». Comparez d'abord la somme du fichier avec `SHA256SUMS.txt` (`Get-FileHash fichier`). Ne désactivez ni
Windows Defender, ni SmartScreen.

## Où sont les fichiers

| Quoi | Où |
|---|---|
| Mod | `<Savage Wind>\BOTW-Seamless-Coop` |
| Sauvegardes et réglages co-op | `<Savage Wind>\BOTW-Seamless-Coop\play` |
| Réglages, journaux, copies de profil | `%LOCALAPPDATA%\BOTW-Seamless-Coop`, ou `data\` à côté de l'EXE en portable |

Savage Wind lui-même et un éventuel dossier `Co-op` d'origine ne sont jamais modifiés. Une mise à jour, une réparation
ou un retour en arrière garde `play`.

## Mises à jour

- Le lanceur lit les versions publiées sur la page GitHub du projet. Canal **Stable** : versions finales seulement.
  Canal **Expérimental** : les bêtas aussi.
- `release.json` décrit chaque fichier (taille, SHA-256). Il est signé en ECDSA P-256 ; la clé publique est dans
  l'EXE. Une version non signée, ou un fichier différent, est refusé. Aucun script reçu n'est exécuté.
- L'installation se fait dans un dossier temporaire, puis par échange. Si elle est interrompue, l'ancienne version
  revient au prochain démarrage. La version précédente reste disponible dans **Maintenance**.
- Rien ne s'installe quand le jeu est ouvert.

## Réseau

- Le jeu utilise un seul port UDP chez l'hôte (47000 par défaut).
- *Tester* pose une question à l'hôte et affiche son temps de réponse, le nombre de joueurs et la version.
- *Diagnostic réseau* vérifie les adresses, le port, la règle du pare-feu, l'UPnP et l'adresse vue par la box.
- **La connexion directe ne marche pas derrière toutes les box.** Avec un CGNAT, ou une box qui refuse d'ouvrir le
  port, utilisez un VPN entre amis (Tailscale, ZeroTier). Un VPN de confidentialité (CyberGhost, NordVPN…) ne
  convient pas pour héberger : le diagnostic le signale.

### Serveur de rendez-vous, plus tard

`ISessionDirectory` (`src/Core/Network.cs`) sépare « trouver l'hôte » du reste. Aujourd'hui, `DirectDirectory` lit
l'adresse ou le code. Un serveur pourra ajouter une seconde implémentation : code court vers adresse publique, puis
relais facultatif. Rien n'est déployé, et rien ne le sera sans accord.

## Construire

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File seamless-launcher\build.ps1 -Test
powershell -NoProfile -ExecutionPolicy Bypass -File seamless-launcher\build.ps1 -Package -KeyFile <clé privée>
```

Le compilateur vient de nuget.org, avec version et SHA-256 fixés ; aucun SDK n'est nécessaire. `-Package` demande un
mod déjà compilé (`Co-op/build_coop.sh`). Résultats dans `build\launcher-dist` : EXE, installateur, ZIP portable, paquet
du mod, `release.json` et sa signature, `SHA256SUMS.txt`.

**Publier** (seulement avec l'accord du responsable) : une version GitHub nommée `v<version>`, avec tous ces fichiers.
La clé privée (`new-release-key.ps1`) reste hors du dépôt. Sans elle, les lanceurs déjà installés refuseront
les versions suivantes : gardez-en une copie sûre.

## Commandes d'essai

`BOTW-Seamless-Coop.exe --cli status|find|check|install|verify|repair|rollback|prepare|play|test|diagnose|backup|restore --file F|uninstall|report`
fait les mêmes actions sans fenêtre. `--selftest DOSSIER` ouvre la fenêtre et photographie chaque page.
