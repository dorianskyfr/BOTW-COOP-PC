# Audit (lecture seule) — projet Switch BOTW-COOP-mod

Source : sous-agent OpenRouter (nemotron-3.5-super-vl:free), 2026-12-20. Les points clés ont été recoupés avec les connaissances de la session principale. Les numéros de version et les nombres de tests sont ceux de la matrice au 13 décembre. Ils restent à revérifier avant toute citation dans MIGRATION_AUDIT.md.

## Architecture
- Plugin C++ exlaunch `subsdk9` pour BOTW 1.9.0 Switch. Il tourne sur Eden et se trouve dans `plugin/overlay/source/program/`. Licence GPL-2.0, car il dépend d'exlaunch.
- Relais Python `tools/relay.py`, en TCP sur le port 47800. Protocole texte avec handshake défi / SHA-256(défi + mot de passe), puis WELCOME, DENY ou REFUSE.
- Branche `feature/multiplayer-4` : protocole suivant, jusqu'à 4 joueurs. Aucune partie réelle à 4 n'a été faite, la 4e instance Eden manque de mémoire.

## Progression collective
- `tools/collective_steps.py` génère `collective_steps.inc`, qui ne contient que des hachages CRC32.
- Une étape se compose de :
  - un déclencheur, le seul drapeau envoyé sur le réseau, rejoué à l'arrivée ou à la reconnexion ;
  - `sets`, les drapeaux à poser ;
  - `clears`, les drapeaux à remettre à zéro ;
  - `after`, l'étape précédente dans la chaîne ;
  - `requires`, le prérequis de quête.
- Application : `flags.cpp` (`ApplyCollectiveSteps`) applique les étapes dans l'ordre, hors événement. Une étape déjà faite n'est jamais rejouée.
- Retrait d'objet remis : `STEP_HANDED_ITEMS` (exemple : `Electric_Relic_Deliver` retire `Obj_Armor_115_Head`), ce qui évite les doubles.
- Chaînes : Rudania (4 étapes), Medoh (6), Naboris (3 avant nab17, 4 avec l'assaut). Ruta fonctionne par synchronisation de drapeaux et télémétrie.

## Combat collectif
- `encounters.cpp`, avec `COOP_COLLECTIVE_KILL` (désactivé par défaut) :
  - Pour `Enemy_SiteBoss_*` et `Enemy_Ganon`, le coup du partenaire peut tuer. Sinon, la vie reste bloquée à 1 PV jusqu'au dernier coup local.
  - Message `ENCD` (dégâts), autorité par ennemi au plus proche (marge 2 m), présence autour du boss entre 60 et 160 m.
- Bête du Fléau : `ENEYE` (yeux indexés), avec les options `beast_eyes` et `beast_intercycle`.

## Échanges d'objets (SQLite)
- `tools/coop_ledger.py`, réglé en WAL, `synchronous=FULL` et `BEGIN IMMEDIATE`.
- Tables : `meta`, `members`, `transfers` (avec durabilité, bonus et valeur du bonus), `events`.
- États : INTENT → ESCROW → ASSIGNED → DELIVERED, plus CANCELLED, REVERTED, DISPUTED et RÉSOLU.
- Fonctionnement :
  - toutes les opérations sont idempotentes ;
  - `reconcile()` s'exécute au chargement d'un point de sauvegarde ;
  - un point d'origine inconnue (TXU) bloque les échanges.
- Pas encore câblé au jeu : le plugin n'envoie pas `PROF`.
- Côté jeu, `transfers.cpp` conserve la durabilité et les bonus. Vérifié sous Eden sur torche, arc, bouclier et épée Attaque +10.

## Matrice de validation (13 décembre, plus Naboris du 20)
| Fonction | Avancement | Niveau |
|---|---|---|
| Ruta | 80 % | E2 assisté |
| Dorefah | 83 % | E2 assisté |
| Medoh | 80 % | E2 assisté |
| Rudania | 70 % | E2 assisté |
| Naboris | 30 % | E2 assisté et manuel |
| Fléaux des créatures | 50 % | — |
| Fléaux du château | 75 % | — |
| Ganon | 80 % | — |
| Bête du Fléau | 40 % | — |
| Épilogue | 0 % | — |

## Connaissances réutilisables sur PC (sans offsets)
- `docs/BETES_TERMINAUX.md` : acteurs et terminaux des quatre créatures.
- `docs/research/2026-12-19_naboris-recherche-carte.md` et `docs/research/2026-12-19_fin-du-jeu-etat.md`.
- `docs/FIN_DU_JEU.md` : GameClear, Demo145_0, Demo148/149, Die_PGanon*.
- `docs/AUDIT_SANCTuAIRES.md` (sic).
- `quest_local_flags.inc`, `ShrineTerminalFlags[]`.
- Catalogue `flags.tsv` (32 563 entrées), généré par `tools/gamedata_names.py` et `build_sync_flags.py`.

## Candidats au portage (par valeur)
1. Journal SQLite des échanges d'objets.
2. Étapes collectives de quêtes : chaînes, rattrapage, retrait des objets remis.
3. COOP_COLLECTIVE_KILL et autorité par ennemi.
4. Données des créatures divines : terminaux, rotations.
5. Groupes de drapeaux partagés et catalogue.
6. Sémantique du relais, notamment le rejeu à la reconnexion.
7. Connaissances sur la fin du jeu.
