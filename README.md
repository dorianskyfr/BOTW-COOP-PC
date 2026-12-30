[![BOTW-COOP-PC · Accéder au lecteur de la bande-annonce](docs/media/botw-coop-pc.jpg)](#bande-annonce)

# BOTW-COOP-PC

Explorez *Breath of the Wild* à plusieurs sur PC. Partez ensemble ou prenez des chemins différents. Quand un ami rejoint la partie, il retrouve son personnage et récupère les étapes de quête que le groupe a déjà franchies.

**[Télécharger le lanceur Windows](https://github.com/dorianskyfr/BOTW-COOP-PC/releases/download/v1.0.0-rc.4.1/BOTW-Seamless-Coop.exe)** · [Guide de démarrage](docs/GUIDE_DEMARRAGE.md) · [Notes de la RC.4.1](https://github.com/dorianskyfr/BOTW-COOP-PC/releases/tag/v1.0.0-rc.4.1) · [Voir la bande-annonce](#bande-annonce)

> [!IMPORTANT]
> **Version d’essai 1.0.0-rc.4.1** · Le mod est conçu pour 2 à 8 joueurs. L’essai à huit a réuni trois instances du jeu et cinq joueurs simulés sur un seul PC. Une partie complète entre deux foyers reste à valider. Gardez une copie de vos sauvegardes avant de commencer.

## Bande-annonce

https://github.com/user-attachments/assets/175bc768-055e-4d38-bde1-f6d13595da72

**1 min 50** · Activez le son dans le lecteur pour écouter la musique. [Télécharger en 1080p60 · 253 Mo](https://github.com/dorianskyfr/BOTW-COOP-PC/releases/download/v1.0.0-rc.1/BOTW-COOP-PC-1080p60.mp4)

## Jouer avec des amis

Chaque joueur doit disposer de Windows 10 ou 11 en 64 bits, d’une carte graphique compatible Vulkan et de sa propre copie Switch de *Breath of the Wild* mise à jour en **1.9.0**. Le jeu tourne nativement sur PC, sans émulateur. Le lanceur installe la version compatible de Savage Wind. Aucun fichier du jeu n’est fourni.

1. **Tous les joueurs** ouvrent le lanceur, choisissent **Installer le jeu**, puis définissent leur pseudo dans **Mon profil**. Vérifiez que vous utilisez tous la même version du mod.
2. **L’hôte** sélectionne **Héberger une aventure**, crée une partie ou reprend la précédente, puis clique sur **Ouvrir la partie**. Envoyez le code en privé à vos amis.
3. **Les invités** choisissent **Rejoindre un ami**, collent le code et cliquent sur **Rejoindre**. L’hôte lance le jeu en premier. Gardez le lanceur ouvert pendant la partie.

Pour une nouvelle aventure, passez l’introduction ensemble et restez proches jusqu’à la paravoile. Pour reprendre plus tard, l’hôte rouvre la même aventure.

[Installation pas à pas](docs/GUIDE_DEMARRAGE.md) · [Dépannage](docs/DEPANNAGE.md) · [Essai sur deux PC](docs/DEUX_PC.md) · [Toutes les versions](https://github.com/dorianskyfr/BOTW-COOP-PC/releases)

## Ce que vous partagez

| En jeu | Ce qui se passe |
| --- | --- |
| **Exploration** | Un arbre abattu tombe aussi chez votre partenaire. Un pilier de glace créé par l’un peut servir de marche à l’autre. |
| **Combat** | Les ennemis ont une réserve de vie commune. Une victoire sur une Créature divine peut donner à chacun son réceptacle et son pouvoir. |
| **Quêtes** | Le mod conserve les étapes accomplies par le groupe. Un joueur qui se reconnecte ou charge une ancienne sauvegarde récupère les étapes manquantes. |
| **Dialogues** | Pour certaines scènes importantes, chaque joueur confirme qu’il est prêt avant le lancement collectif. |
| **Coffres, sanctuaires, butin** | En mode normal, chacun reçoit sa part, même loin de l’autre. En coopération libre, chacun garde son butin. Avec l’inventaire partagé, le contenu rejoint le sac commun une seule fois. |

### Dans la bande-annonce

**[Télécharger la vidéo](https://github.com/dorianskyfr/BOTW-COOP-PC/releases/download/v1.0.0-rc.1/BOTW-COOP-PC-1080p60.mp4)** · 1 min 50 · 1080p à 60 images/s · 253 Mo

Les vues **Hôte** et **Invité** proviennent de deux instances locales filmées simultanément. Comparez la chute du pin à **0:38**, le pilier de glace à **0:47**, le camp ennemi à **1:12** et le coucher de soleil dans deux régions à **1:30**.

Les prises utilisent une caméra libre adaptée pour le tournage et des commandes de test pour déclencher certaines actions. Le coucher de soleil est accéléré. La musique et les bruitages ont été créés pour le montage.

### Où en sont les essais ?

Les essais assistés ont couvert le Plateau du Prélude, plusieurs quêtes, des combats de boss et la reprise de partie. Le mode Expert et les DLC restent partiellement testés, notamment la dernière partie de l’Épreuve de l’épée et la suite de l’Ode aux Prodiges. Les échanges directs d’objets sont désactivés par défaut.

[État de chaque fonctionnalité](docs/MATRICE_VALIDATION.md) · [Comptes rendus des essais](docs/evidence/) · [Règles de synchronisation](docs/AUTORITE.md)

## Aider le projet

Pour [signaler un problème](https://github.com/dorianskyfr/BOTW-COOP-PC/issues), indiquez la version, le rôle de chaque joueur, le lieu et les actions qui ont précédé le problème. Retirez les codes de partie, mots de passe et données personnelles des captures et des journaux.

<details>
<summary><strong>Compiler et tester sous Windows</strong></summary>

Cette branche cible **Savage Wind 0.7.2-beta.1**. La candidate locale **1.0.0-rc.4.2**, au **protocole 251**, exige la même version chez tous les joueurs. Le téléchargement indiqué ci-dessus reste celui de la dernière version publique.

```powershell
powershell -ExecutionPolicy Bypass -File Co-op\build_coop.ps1 -Setup
```

Placez le dossier `build/coop-dist/Co-op` dans le dossier de Savage Wind, puis lancez `Co-op\Savage Wind Co-op.exe`.

- `tools/seamless/run_tests.ps1` exécute les tests automatiques.
- `tools/seamless/run_multi.ps1` lance plusieurs instances locales.

[Contribution](CONTRIBUTING.md) · [Consignes du dépôt](AGENTS.md) · [Points de contrôle](docs/CHECKPOINTS.md) · [Mesures de performances](docs/evidence/2026-12-20_phase2-3-lancement-et-instances-locales.md)

</details>

[Feuille de route](ROADMAP.md) · [Journal de développement](PROGRESS.md) · [Historique des versions](CHANGELOG.md) · [Audit](MIGRATION_AUDIT.md) · [Plan de migration](MIGRATION_PLAN.md)

## Crédits et licence

**BOTW Seamless Coop** est développé par [dorianskyfr](https://github.com/dorianskyfr) dans la continuité de [BOTW-COOP-mod sur Switch](https://github.com/dorianskyfr/BOTW-COOP-mod). La progression collective s’appuie sur le multijoueur de **[Savage Wind Co-op](https://github.com/Jaumjvrs/SavageWind-Coop)**, créé par Jaumjvrs et ses [contributeurs](docs/upstream/README-SavageWind-Coop.md#credits-and-license), et sur **[Savage Wind](https://github.com/Revivedx/SavageWindRecomp)** de Revivedx et ses contributeurs.

Code sous [licence MIT](LICENSE). *The Legend of Zelda: Breath of the Wild* © Nintendo. Projet communautaire non officiel, sans affiliation avec Nintendo ni approbation de sa part.
