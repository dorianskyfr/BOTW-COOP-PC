# MIGRATION_PLAN — BOTW Seamless Coop natif (base Savage Wind Co-op)

Ce plan découle de `MIGRATION_AUDIT.md`. Les manques y sont numérotés G1 à G15.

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
1. **Identité persistante (G7).** Identifiant de profil durable par joueur, échangé à l'arrivée. L'hôte garde un état par profil sur disque (étapes appliquées, transactions en cours).
2. **Étapes collectives de quêtes (G1, G2, G3).** Livré le 2026-12-20 dans `seamless_progress.inc`, niveaux C, A et E ([preuve](docs/evidence/2026-12-20_seamless-progression-casque.md)).
   - [x] Modèle de `collective_steps.py` porté : déclencheur, `sets`, `clears`, `after`, `requires`, objet remis (`seamless_steps.inc`, 13 étapes). La table est écrite en C ; un générateur pourra suivre quand elle grandira.
   - [x] Journal persistant (`<données>/seamless/journal.tsv`) des étapes et des drapeaux de quête, avec leurs objets.
   - [x] Application ordonnée hors événement, sans doublon.
   - [x] Rattrapage à l'arrivée et à la reconnexion.
   - [x] Retrait de l'objet remis chez tous.
   - [x] Rétablissement après le chargement d'une sauvegarde plus ancienne.
   - [x] Progression à toute distance (`global_prog` dans `gate.inc`), sans l'option « Shared progression ».
   - [x] Exemple du casque du Tonnerre, étapes 2, 3, 5, 6 et 7, en jeu natif. Les étapes 1 et 4 ont été jouées à la main sur Switch.
   - [ ] Chaînes restantes : fin de Naboris, Ruta, quêtes principales hors créatures, Plateau.
   - [ ] Identifiant de partie dans la sauvegarde, à la place de l'heuristique.
   - [ ] Séparer les journaux Normal et Expert.
   - [ ] Remise à Riju jouée en natif, et essai à 3 joueurs.
3. **Échanges d'objets durables (G6).**
   - Journal transactionnel (états INTENT → ESCROW → ASSIGNED → DELIVERED, CANCELLED, REVERTED, DISPUTED), idempotent.
   - Rapprochement avec la sauvegarde au chargement d'un point.
   - Durabilité et bonus conservés.
   - Inventaire plein : l'échange reste en attente.
   - Interface : un menu « Donner » qui étend celui des plats (`dishinv.inc`).
   - Stockage : SQLite (amalgamation) seulement si un journal append-only ne suffit pas.
4. **Fin des créatures divines (G4).** Réceptacle et pouvoir de Prodige pour chaque joueur, y compris un joueur éloigné ou arrivé plus tard.
5. **Fin du jeu (G5).** Mort de la Bête pour tous, générique, GameClear, sauvegarde étoilée, contrôle après rechargement.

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
