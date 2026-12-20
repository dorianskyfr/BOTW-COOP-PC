# MIGRATION_AUDIT — BOTW Seamless Coop → base Savage Wind Co-op (PC natif)

Date : 2026-12-20. Branche : `seamless-native`, partie de Savage Wind Co-op 0.6.9.5 (commit `f3823dd`, protocole 128).

Cet audit vient d'une lecture du code. Ni le jeu ni les tests n'ont été lancés pour l'écrire. Les fonctionnalités annoncées par Savage Wind Co-op ne sont donc **pas considérées comme validées** tant qu'un essai ne l'a pas montré.

Rapports détaillés, avec références `fichier:ligne` : `docs/migration/audit/` (`sw_network.md`, `sw_progression.md`, `sw_combat_world_audio.md`, `switch_project.md`).

## 1. Les deux projets

| | BOTW-COOP-mod (Switch) | Savage Wind Co-op (PC) |
|---|---|---|
| Cible | Jeu Switch 1.9.0 sous émulateur (Eden), plugin exlaunch `subsdk9` | Recompilation native du même exécutable Switch 1.9.0 (Savage Wind 0.7.1-beta.1) |
| Code coop | C++ (`plugin/overlay/source/program/`) et relais Python | C (`runtime/coop.c`, `runtime/coop/*.inc`, environ 4 Mo), réseau dans `runtime/coop_net.c` |
| Réseau | Relais TCP 47800, protocole texte, défi SHA-256 et mot de passe | UDP 47000 en étoile (hôte et 7 invités), étiquette SipHash dérivée du code de salle, Steam en option |
| Joueurs | 2 (4 sur `feature/multiplayer-4`, non validé à 4 réels) | 2 à 8, écran partagé jusqu'à 4 |
| Licence | Code mod GPL-2.0, à cause d'exlaunch | MIT (Savage Wind Recomp et LAS Recomp) ; `third_party/` garde ses propres licences |
| Fichiers du jeu | Jamais distribués | Jamais distribués : chaque PC fabrique les siens depuis son propre dump |

**Point technique clé.** Savage Wind exécute le code recompilé de l'exécutable **Switch 1.9.0**. Ses appels natifs utilisent donc les adresses d'origine (exemple : `A_EVT_CALL` = 0x700110d590). Les fonctions, structures et décalages identifiés pour notre plugin, qui vise aussi la 1.9.0, se comparent directement. On peut appeler les mêmes fonctions du jeu (GameDataMgr, PouchItem, EventMgr…), mais par le mécanisme `guest_call` de Savage Wind au lieu de hooks exlaunch.

## 2. Licences et redistribution
- Savage Wind Co-op est sous licence MIT. On peut modifier, fusionner et redistribuer, à condition de garder l'avis de copyright (Revivedx et contributeurs, Peiikai/LAS Recomp, Jaumjvrs) et la licence.
- Notre plugin Switch est sous GPL-2.0 parce qu'il est lié à exlaunch. **On n'y reprend aucun code lié à exlaunch.** On reprend les **concepts, données et outils Python** qui nous appartiennent : étapes collectives, journal SQLite, catalogues de drapeaux, recherches. Le nouveau code natif est écrit pour Savage Wind et publié sous MIT, comme sa base.
- Rien de Nintendo n'est inclus : ni romfs, ni exefs, ni code généré.
- **Aucun obstacle juridique identifié.** Un dépôt séparé est possible, mais il ne sera pas publié sans l'accord de Dorian. Le remote `upstream` est configuré en lecture seule (push désactivé).

## 3. Ce que Savage Wind Co-op fait déjà (à réutiliser, pas à refaire)
| Domaine | Présent | Remarques |
|---|---|---|
| Réseau | UDP, MTU auto, version exacte, validation champ par champ, anti-usurpation, UPnP, Steam SDR | Fiabilité : file de 128 événements, ACK cumulatif, renvoi dans chaque paquet |
| Joueurs | 2 à 8, MULTIWORLD, arrivée et départ, reconnexion (même session, NAT, quitter puis rejoindre) | Pas d'identité persistante ni de migration d'hôte |
| Communication | Voix de proximité Opus, pings, flèches sur la carte, marqueurs partagés, étiquettes de nom, panneau de groupe, téléportation vers un partenaire | **Pas de chat textuel** |
| Ennemis | Propriétaire unique (le plus proche, marges, verrous), PV `départ − dégâts locaux − dégâts partenaire`, KILLPASS, FARDEATH, ennemis supplémentaires, PV par joueur | Mort et butin propres à chaque jeu |
| Boss | Fléaux, Ganon, Bête : ennemis partagés à grand rayon ; drapeaux de mort partagés ; rattrapage `castle_catch_up` | Cinématiques du château propres à chaque joueur ; GameClear propre à chaque joueur |
| Réanimation | Game Over, fenêtre de 30 s ou destin partagé (option de l'hôte) | |
| Monde | Objets physiques, portés, plaques, rails, eau, feux, arbres, objets cassables, objets au sol, heure, météo, lune de sang, foudre, faune placée | Autorité définie par type ; ONEWORLD (butin unique) expérimental à 2 joueurs |
| Histoire | Drapeaux en liste blanche (sanctuaires, tours, runes, paravoile, environ 150 familles de quêtes, créatures, château, souvenirs) ; « Shared progression » ; `orbcatch` ; anti-doublon #144 | Rattrapage partiel, voir §4 |
| Créatures divines | Entrée (cinématique à 400 m), terminaux, compteur recalculé, Fléau, réannonce dans la créature, rejoindre un partenaire dans une créature | Réceptacle et pouvoir de Prodige sans code dédié |
| Cinématiques | EV_STORY + STORYWAIT (départ commun, attente de 120 s au plus), EVCALM | Une partie seulement ; passage non synchronisé |
| Inventaire | Inventaire partagé (option, par écarts de quantité, aligné sur le plus haut), rubis partagés, don de plats | Durabilité et bonus perdus |
| Sauvegarde | Copie coop séparée ; « Host saves for everyone » | Sauvegarde étoilée non gérée |
| Interface | Menu Co-op, lanceur avec mise à jour vérifiée et retour arrière, écran partagé, réglages | |
| Tests | `tests/test_coop_net.c` (environ 20 modes) et 9 tests ciblés en CI (MSYS2) | Pas de test multiprocessus, de charge ni de bande passante |

## 4. Manques par rapport aux objectifs Seamless
Classés par priorité. **P0** : bloque « finir toute l'histoire ensemble ». **P1** : qualité de l'expérience. **P2** : ensuite.

| # | Manque | Priorité | Ce que notre projet apporte |
|---|---|---|---|
| G1 | Rattrapage des **quêtes et de l'histoire** pour qui arrive tard ou se reconnecte (« Steps done while not connected are not caught up », `world.inc:171`) | P0 | Étapes collectives (`collective_steps.py`) : déclencheur unique, rejeu à l'arrivée, application ordonnée hors événement, prérequis, pas de doublon |
| G2 | Progression collective à distance seulement avec Shared progression (sinon 40 m) ; une action collective faite au loin ne fait pas progresser le groupe | P0 | Chaînes collectives Rudania, Medoh, Naboris, et méthode pour les autres quêtes |
| G3 | Objets de quête et récompenses transmis seulement en direct (fenêtre de 6 s), perdus si l'événement est manqué ; doublons si deux joueurs finissent en même temps | P0 | `STEP_HANDED_ITEMS` (retrait de l'objet remis chez tous), journal persistant |
| G4 | Réceptacle et pouvoir de Prodige après chaque Fléau : rien de dédié | P0 | Recherches Ruta, Medoh, Rudania, Naboris (`BETES_TERMINAUX.md`, preuves) |
| G5 | Fin du jeu : GameClear, générique, **sauvegarde étoilée**, joueur éloigné à la mort de la Bête | P0 | `FIN_DU_JEU.md`, `research/2026-12-19_fin-du-jeu-etat.md` |
| G6 | **Échanges d'objets** : seuls les plats ; durabilité et bonus perdus ; pas de gestion de l'inventaire plein ; pas de reprise après déconnexion | P0 | Journal SQLite (`coop_ledger.py`), `transfers.cpp` (durabilité et bonus vérifiés sous Eden) |
| G7 | Identité persistante, état par joueur conservé chez l'hôte, reconnexion sans perte | P0 | Profils durables (`members`), rejeu par le relais |
| G8 | Monde partagé : butin, coffres et objets cassables propres à chaque joueur par défaut ; portes visuelles ; arbres qui repoussent ; faune apparue en cours de partie | P1 | Groupes de drapeaux partagés (coffres, camps, objets de carte) |
| G9 | Dialogues que le partenaire peut suivre ; passage de cinématique synchronisé ; cinématiques personnelles | P1 | Rien d'abouti : à concevoir |
| G10 | Chat textuel | P1 | — |
| G11 | Mot de passe de session plus fort (code de 40 bits, pas d'échange de clé) | P1 | Défi-réponse SHA-256 du relais (le concept) |
| G12 | Migration d'hôte | P2 | — |
| G13 | Mesures : bande passante, CPU, coût par joueur ; tests à 4 et 8 joueurs | P1 | Méthode de mesure (`perf:` du plugin), matrice de validation |
| G14 | Audio des Prodiges et des runes, vérifié à l'écoute | P2 | — |
| G15 | Fiabilité des événements relayés (perte si la file est pleine, pas de minuteur) | P1 | — |

## 5. Incompatibilités et points d'attention
- **Version liée** : chaque version de Savage Wind Co-op vise une version précise de Savage Wind (aujourd'hui 0.7.1-beta.1). Il faudra suivre l'upstream et rebaser régulièrement.
- **Style du code** : très gros fichiers `.inc` inclus dans `coop.c`, avec des réglages par variables `SAVAGEWIND_COOP_<NAME>`. On ajoute nos systèmes en **nouveaux fichiers** (`runtime/coop/seamless_*.inc`) avec leurs propres interrupteurs, pour garder les fusions avec l'upstream simples.
- **Protocole** : la version doit correspondre exactement (128). Nos ajouts changeront la version : `COOP_VERSION` passe à une valeur à nous. Une session Seamless ne parlera donc pas à une session upstream, et c'est voulu.
- **SQLite** : le runtime n'en dépend pas aujourd'hui. On l'ajoute seulement si le journal persistant l'exige (amalgamation `sqlite3.c`, domaine public, dans `third_party/`). Sinon, un journal plus simple suffit : fichier append-only avec fsync.
- **Python** : sur PC, le relais Python n'a plus de raison d'être. Le journal et les étapes collectives passent dans le runtime C ; les générateurs Python (catalogues de drapeaux, `collective_steps.py`) restent des outils de build.
- **Fins de ligne** : le dépôt exige LF (`core.autocrlf=false`), sinon l'identifiant gamelib change.

## 6. Priorités retenues
1. Phase 2 : compiler et lancer Savage Wind Co-op sans modification ; tests réseau automatiques.
2. Phase 3 : valider le multijoueur existant en local, avec 2 instances sur ce PC.
3. Phase 4 :
   - d'abord G1, G2, G3 et G7 (étapes collectives et identité persistante) ;
   - puis G6 (échanges durables) ;
   - puis G4 et G5 (fin des créatures et fin du jeu).
4. Ensuite, P1 et P2 selon le `MIGRATION_PLAN.md`.
