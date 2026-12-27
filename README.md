# BOTW Seamless Coop — PC natif

**Zelda: Breath of the Wild en coopération seamless, en natif sur PC, jusqu'à 8 joueurs.** Toute l'aventure se joue à plusieurs dans un même monde : les quêtes avancent pour toute l'équipe, une victoire compte pour tous, et un joueur qui arrive en retard ou se reconnecte récupère ce qu'il a manqué.

> ⚠️ **Projet en développement.** Une [version d'essai](https://github.com/dorianskyfr/BOTW-COOP-PC/releases) est disponible, sans version stable pour l'instant. Ce qui est annoncé ci-dessous est marqué avec son niveau de validation réel. Le détail se trouve dans [docs/MATRICE_VALIDATION.md](docs/MATRICE_VALIDATION.md). Rien n'est « fini » tant que ce n'est pas validé en jeu.

C'est la suite PC de mon projet Switch [BOTW-COOP-mod](https://github.com/dorianskyfr/BOTW-COOP-mod). Le moteur est [Savage Wind Co-op](https://github.com/Jaumjvrs/SavageWind-Coop), le coop de la recompilation statique [Savage Wind](https://github.com/Revivedx/SavageWindRecomp). Le jeu tourne nativement, sans émulateur.

## Pourquoi ce projet
Savage Wind Co-op apporte déjà un excellent multijoueur : réseau jusqu'à 8 joueurs, ennemis partagés, écran partagé, voix, réanimation. Il ne le refait pas. Il y ajoute ce que le projet Switch a construit pour l'**aventure entière** :

| Apport Seamless | État |
|---|---|
| **Progression collective** : un journal persistant des étapes de quête avec leurs objets. Les retardataires et les joueurs qui se reconnectent rattrapent ce qu'ils ont manqué. La progression compte à toute distance. | Testé en jeu (exemple du casque du Tonnerre) |
| **Étapes de quête collectives** : une action d'un joueur fait avancer la quête de toute l'équipe, avec tous ses effets. Un objet remis à un PNJ disparaît de chaque inventaire. | Rudania, Medoh, Naboris : testé en jeu à deux |
| **Rétablissement après chargement** : les étapes manquantes d'une sauvegarde plus ancienne sont rétablies. | Testé en jeu |
| Victoire collective sur les Créatures divines et Ganon ; réceptacles et pouvoirs de Prodige pour chaque joueur ; fin du jeu et sauvegarde étoilée pour tous | Testé en jeu à deux |
| Dialogues importants lancés ensemble, quand chaque joueur a dit oui | Testé en jeu à deux (Plateau, Impa, Dorefah, Kaï) |
| Identité de joueur persistante, personnages enregistrés chez l'hôte | Testé en jeu à deux |
| Échanges d'objets durables (durabilité et bonus conservés, sans perte ni doublon) | Désactivés par défaut |
| Mode Expert à plusieurs | Création, reprise et vie des ennemis testées en jeu à deux ; longue partie pas encore jouée |
| DLC à plusieurs : Épreuve de l'épée, Ode aux Prodiges | En partie testé à deux ([matrice](docs/MATRICE_VALIDATION.md)) |

L'ordre de travail est dans [ROADMAP.md](ROADMAP.md) et le journal de bord dans [PROGRESS.md](PROGRESS.md).

## Ce qu'il faut
- **Ta propre copie** de *Breath of the Wild* pour Switch, en version 1.9.0, extraite de ta console. Aucun fichier du jeu n'est fourni ici et aucun ne le sera.
- Savage Wind 0.7.2-beta.1 exactement pour ce code source (les versions publiées jusqu'à la 0.9.0-beta.8 demandent la 0.7.1-beta.1), installé et préparé avec ton dump (voir le projet Savage Wind).
- Windows 10 ou 11 et une carte graphique Vulkan.

Mesuré sur un Ryzen 5 5600X, une RTX 3070 et 32 Go de RAM : 60 FPS dans le monde ; environ 6,5 Go de RAM par instance ([mesures](docs/evidence/2026-12-20_phase2-3-lancement-et-instances-locales.md)).

## Compiler et essayer
Pour jouer, téléchargez `BOTW-Seamless-Coop.exe` dans la [dernière version d'essai](https://github.com/dorianskyfr/BOTW-COOP-PC/releases) et suivez le [guide de démarrage](docs/GUIDE_DEMARRAGE.md). Pour compiler depuis le code source :

```powershell
powershell -ExecutionPolicy Bypass -File Co-op\build_coop.ps1 -Setup   # outils (MSYS2, Python) puis compilation
```

Le dossier obtenu, `build/coop-dist/Co-op`, se place dans le dossier de Savage Wind. On lance ensuite `Co-op\Savage Wind Co-op.exe`. Tous les joueurs d'une partie doivent avoir la même version : le protocole Seamless (246) refuse les versions upstream de Savage Wind Co-op.

Pour les tests :
- `tools/seamless/run_tests.ps1` lance tous les tests automatiques.
- `tools/seamless/run_multi.ps1` lance plusieurs instances locales.

Voir [AGENTS.md](AGENTS.md) et [docs/CHECKPOINTS.md](docs/CHECKPOINTS.md).

## Documentation
- [MIGRATION_AUDIT.md](MIGRATION_AUDIT.md) : comparaison des deux projets, manques G1 à G15.
- [MIGRATION_PLAN.md](MIGRATION_PLAN.md) : les phases.
- [docs/MATRICE_VALIDATION.md](docs/MATRICE_VALIDATION.md) : niveau réel de chaque fonction (compilé, tests automatiques, essai en jeu, LAN…).
- [docs/AUTORITE.md](docs/AUTORITE.md) : quel joueur décide de quoi (ennemis, boss, objets, heure, règles), et ce qui se passe si quelqu'un part.
- [docs/evidence/](docs/evidence/) : preuves des essais.
- [CHANGELOG.md](CHANGELOG.md) : section « BOTW Seamless Coop » en tête.
- [docs/upstream/README-SavageWind-Coop.md](docs/upstream/README-SavageWind-Coop.md) : README d'origine de Savage Wind Co-op, avec toutes ses fonctions.

## Crédits et licence
- **Savage Wind** : Revivedx et ses contributeurs.
- **Savage Wind Co-op** : Jaumjvrs et ses contributeurs (liste complète dans le [README d'origine](docs/upstream/README-SavageWind-Coop.md#credits-and-license)).
- **BOTW Seamless Coop** : dorianskyfr. Les étapes de quête et les recherches viennent du projet Switch BOTW-COOP-mod.

Licence MIT ([LICENSE](LICENSE)), comme le projet d'origine. *The Legend of Zelda: Breath of the Wild* est © Nintendo. Ce projet n'est ni affilié à Nintendo ni approuvé par Nintendo.
