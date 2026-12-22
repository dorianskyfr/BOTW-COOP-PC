# MIGRATION_PLAN — BOTW Seamless Coop natif (base Savage Wind Co-op)

Ce plan découle de `MIGRATION_AUDIT.md`. Les manques y sont numérotés G1 à G15.

## Reprise après lecture

Toute lecture observée par hostsave invalide le contrôle précédent, y compris si le joueur reste dans la même zone. [Régression et vérification](docs/evidence/2026-12-21_riju-distance.md).

## Validation du 21 décembre

[Remise à Riju en jeu](docs/evidence/2026-12-21_riju-catalogue.md) et contrôle du catalogue local en lecture seule. Conserver la distinction entre la scène partagée à proximité et l’application à distance du journal.

## Sprints 7 et 8

Les combats scénarisés passent par des invitations (événement 204) et les voix de Zelda par un identifiant (événement 205), sans changement de protocole (243). Principe retenu : on transmet une décision ou un identifiant, jamais un son, un texte ou une position imposée ; chaque jeu joue ses propres scènes.

## Sprint 3 du 21 décembre

G6 utilise le protocole 243 et un registre à écrivain unique par profil. L’intégration reste optionnelle. Tant que les mutations natives et leur reprise après interruption restent à démontrer, seuls les reçus déjà connus sont traités. G5 distingue une fin reçue d’une fin jouée. Les essais suivants doivent couvrir une déconnexion pendant la victoire et le rechargement étoilé. [Preuves](docs/evidence/2026-12-21_sprint3.md).

## Principes
- **Réutiliser** ce que Savage Wind Co-op fait déjà : réseau, propriétaire unique des ennemis, monde, voix, écran partagé. Ce qui fonctionne n'est pas redéveloppé.
- **Ajouter**, ne pas réécrire.
  - Nos systèmes vont dans de nouveaux fichiers `runtime/coop/seamless_*.inc`, chacun désactivable par `SAVAGEWIND_COOP_SEAMLESS_<NAME>=0`.
  - Les fichiers upstream reçoivent seulement les points d'accroche nécessaires, pour que le rebase sur l'upstream reste simple.
- **Fonctions du jeu avant écritures mémoire.** Appeler `GameDataMgr`, `PouchItem`, `EventMgr`… via `guest_call` aux adresses 1.9.0. Ce sont les mêmes que celles de notre plugin Switch.
- **Protocole.** Les messages nouveaux sont des événements fiables `COOP_EV_SEAMLESS_*` (200 et plus). La version est **241** (Seamless 1), au lieu de 128 : une session Seamless refuse une session upstream à la poignée de main. Le lanceur cherche ses mises à jour dans les releases de BOTW-COOP-PC, pas dans celles de l'upstream.
- **Validation par niveaux**, sans jamais sauter un niveau :
  1. implémenté ;
  2. compilé ;
  3. tests automatiques ;
  4. simulation ;
  5. essai en jeu assisté (outils de pilotage, documentés) ;
  6. essai manuel ;
  7. LAN ;
  8. VPN ;
  9. validation complète.

  Les essais LAN, VPN et multi-PC sont réservés à Dorian.
- **Interdits** :
  - forcer des PV, des victoires ou des drapeaux avec les outils de développement ;
  - présenter des partenaires simulés comme des joueurs réels ;
  - distribuer des fichiers du jeu ;
  - publier sans l'accord de Dorian.

## Phases

### Phase 1 — Audit ✅ (2026-12-20)
`MIGRATION_AUDIT.md` et rapports détaillés dans `docs/migration/audit/`.

### Phase 2 — Compiler et lancer Savage Wind Co-op sans modification
- [x] MSYS2 et outils (`Co-op/build_coop.ps1 -Setup`).
- [x] Compilation du dossier Co-op 0.6.9.5, protocole 128.
- [x] Tests automatiques : `test_coop_net` (20 modes, y compris `names`, `rejoin`, `utf8` et `multi-dish`, absents de la CI), plus 9 tests ciblés. Tous réussis.
- [x] Savage Wind 0.7.1-beta.1 installé à part (`../sw071`), avec `swgame.dll` construit depuis le dump 1.9.0 de Dorian.
- [x] Premier lancement solo : arriver dans le monde, mesurer FPS et frametime ([preuve](docs/evidence/2026-12-20_phase2-3-lancement-et-instances-locales.md)).

### Phase 3 — Valider le multijoueur existant (local)
- [x] 2 instances sur ce PC (loopback) : connexion hôte et invité, échange d'état, étiquettes de nom.
- [ ] 2 instances : avatar séparé visible, ennemis partagés, objets, heure, météo (il faut déplacer un joueur).
- [ ] Écran partagé à 2.
- [x] 3 instances : coût CPU, GPU et RAM par instance ; limites notées.
- [ ] 4 instances (environ 26 Go de RAM nécessaires : réglage plus léger à trouver).
- [ ] Mesures de référence (5600X, 3070 Ti, 32 Go) : FPS moyens, 1 % low, frametime, CPU, GPU, RAM, VRAM, débit réseau par joueur.
- Preuves dans `docs/evidence/`, synthèse dans `docs/MATRICE_VALIDATION.md`.

### Phase 4 — Intégrer nos systèmes collectifs (P0)
Ordre retenu :
1. **Identité persistante (G7).** Livrée le 2026-12-20 dans `seamless_identity.inc`, niveau E ([preuve](docs/evidence/2026-12-20_g4-g7-recompenses-identites.md)).
   - [x] Identifiant durable par installation (`<données>/seamless/identity.txt`, 32 chiffres hexadécimaux), jamais le pseudo ni l'emplacement réseau.
   - [x] « Hello » à chaque nouvelle session, roster des joueurs rencontrés (`roster.tsv`).
   - [x] Chaque entrée du journal garde l'identifiant de son auteur.
   - [x] Doublons : un même identifiant dans deux emplacements donne la main au dernier « hello ». C'est le cas d'une reconnexion vue avant la fin du délai de l'ancien emplacement.
   - [x] Conservé au redémarrage et à la reconnexion, testé à 3 instances.
2. **Étapes collectives de quêtes (G1, G2, G3).** Livré le 2026-12-20 dans `seamless_progress.inc`, niveaux C, A et E ([preuve](docs/evidence/2026-12-20_seamless-progression-casque.md)).
   - [x] Modèle de `collective_steps.py` porté : déclencheur, `sets`, `clears`, `after`, `requires`, objet remis (`seamless_steps.inc`, 13 étapes). La table est écrite en C ; un générateur pourra suivre quand elle grandira.
   - [x] Journal persistant (`<données>/seamless/journal.tsv`) des étapes et des drapeaux de quête, avec leurs objets.
   - [x] Application ordonnée hors événement, sans doublon.
   - [x] Rattrapage à l'arrivée et à la reconnexion.
   - [x] Retrait de l'objet remis chez tous.
   - [x] Rétablissement après le chargement d'une sauvegarde plus ancienne.
   - [x] Progression à toute distance (`global_prog` dans `gate.inc`), sans l'option « Shared progression ».
   - [x] Exemple du casque du Tonnerre, étapes 2, 3, 5, 6 et 7, en jeu natif. Les étapes 1 et 4 ont été jouées à la main sur Switch.
   - [ ] Chaînes restantes : fin de Naboris, Ruta, quêtes principales hors créatures, Plateau. Le générateur `tools/seamless/gen_steps.py` mesure une étape entre deux sauvegardes ; il a été vérifié sur la remise du casque, où il retrouve exactement l'étape portée à la main. Les libérations de Ruta et de Medoh et le retour au roi Zora n'ont pas besoin d'étape : leurs drapeaux de quête passent déjà par FARQUEST, et les récompenses par G4.
   - [x] Identifiant de partie par profil de sauvegarde (`<sauvegardes>/seamless/<normal|expert>/playthrough.txt`), avec le journal à côté. L'heuristique ne sert plus qu'à repérer une sauvegarde d'une autre partie copiée dans le profil.
   - [x] Journaux Normal et Expert séparés ; les entrées d'un joueur dans l'autre mode sont refusées. Expert compilé, non testé en jeu.
   - [ ] Remise à Riju jouée en natif.
   - [x] Essai à 3 joueurs, avec la reconnexion d'un joueur (Rudania, G4).
3. **Échanges d'objets durables (G6).**
   - [x] Registre local append-only par identité, partie et mode. Le destinataire est fixé dès INTENT. ESCROW reste en attente si le sac est plein. Le journal enregistre DELIVERED, CANCELLED, REVERTED ou DISPUTED.
   - [x] Tests de calcul des écarts entre un point de sauvegarde et le registre courant, avec contrôle des empreintes.
   - [ ] Relier les marqueurs à la fermeture effective du fichier et au chargement du bon emplacement. Bloquer les échanges pendant ces opérations.
   - Rapprochement avec la sauvegarde au chargement d'un point.
   - Durabilité et bonus conservés.
   - Inventaire plein : l'échange reste en attente.
   - Interface : un menu « Donner » qui étend celui des plats (`dishinv.inc`).
   - Stockage : SQLite (amalgamation) seulement si un journal append-only ne suffit pas.
4. **Fin des créatures divines (G4).** Livrée dans `seamless_rewards.inc`. Réceptacle et pouvoir de Prodige pour chaque joueur, y compris un joueur éloigné ou arrivé plus tard. Niveau E pour Rudania, à 3 joueurs.
   - [x] `Clear_Remains*` dans le journal : rattrapage, et amorçage depuis la sauvegarde.
   - [x] Capacité du Prodige (`Obj_HeroSoul_*`), comme le correctif de chargement du jeu, et `Find_4Relic_NthClear`.
   - [x] Réceptacle (+4 quarts, `Get_HeartUtuwa_*`), jamais dans la créature elle-même.
   - [x] Le réceptacle posé sur la carte reste propre à chaque joueur.
   - [ ] Libération jouée en direct à deux dans une créature ; effets réels des 4 pouvoirs.
5. **Fin du jeu (G5).** Mort de la Bête pour tous, générique, GameClear, sauvegarde étoilée, contrôle après rechargement.
   - [x] `seamless_ending.inc` : la mort de la Bête vaut pour un joueur éloigné, par le rattrapage de l'amont qui lance le flux du jeu lui-même, et pour un joueur absent, par le journal. Rien n'est forcé. Compilé, non testé en jeu.
   - [ ] Combat final à deux en natif, générique, deux sauvegardes étoilées.

### Phase 5 — Valider toute l'histoire
Plateau, 4 runes, paravoile, Cocorico, Impa, Elimith, souvenirs, sanctuaires, tours, Ruta, Medoh, Rudania, Naboris, pouvoirs des Prodiges, château, Ganon, Bête, épilogue, générique, sauvegardes étoilées. Les journaux et les points de reprise du projet Switch servent de guide.

### Phase 6 — Monde partagé (P1)
- Autorité unifiée et documentée par type d'élément.
- Butin et coffres partagés, avec option de répartition.
- Portes réelles.
- Camps et objets cassables persistants.
- Faune apparue en cours de partie.
- Dialogues que le partenaire peut suivre.
- Passage de cinématique synchronisé (G8, G9).

### Phase 7 — Stabilité à 4 puis 8 joueurs
- Fiabilité des événements relayés (G15).
- Mesures et tests de charge (G13).
- Chat textuel (G10).
- Mot de passe renforcé (G11).
- Migration d'hôte si réalisable (G12).

### Phase 8 — Performances, interface, distribution
- Mesures comparées : natif, Eden, Ryujinx.
- Installeur et détection du jeu (le lanceur Co-op existe déjà).
- Mise à jour avec retour arrière (déjà présent, à adapter à notre canal).
- RC privée. **Pas de release sans autorisation.**

## Organisation des agents
Le chef de projet (cette session) garde l'intégration, la relecture des diffs et les tests.

| Agent | Domaine | Écrit dans |
|---|---|---|
| 1 | Audit, architecture native, intégration | `MIGRATION_*`, accroches dans `coop.c` |
| 2 | Progression collective, histoire | `runtime/coop/seamless_steps*.inc`, `tools/seamless_steps.py` |
| 3 | Combat, physique, monde partagé | `runtime/coop/seamless_world*.inc` |
| 4 | Réseau, multijoueur, reconnexion | `runtime/coop/seamless_net*.inc`, `tests/test_seamless_net*.c` |
| 5 | Audio, dialogues, cinématiques, interface | `runtime/coop/seamless_story*.inc`, `runtime/ui/*` (liste fermée) |
| 6 | Tests, performances, packaging | `tests/`, `tools/perf_*`, `docs/evidence/` |

- Les délégations qui écrivent passent par des worktrees séparés, avec des chemins d'écriture disjoints.
- Fournisseurs : modèles gratuits en priorité, selon `CLAUDE.md`. GPT Plus est à utiliser dès qu'il sera authentifié dans T3 Code. En cas de panne, sous-agents natifs.
