# 2026-12-20 : identités durables (G7) et récompenses des Créatures divines (G4), à 2 puis 3 joueurs

Build : `seamless-native`, protocole 242, `Co-op/build_coop.sh` (MSYS2 UCRT64). Tests unitaires : 30/30 (`tools/seamless/run_tests.ps1`), dont `test_seamless_progress` j7 (identifiants, format du journal, doublons, 8 joueurs, modes).

Les essais tournent sur un seul PC, en instances locales lancées par `tools/seamless/run_multi.ps1`. Ce sont trois instances du jeu, pas trois personnes. Elles partent de sauvegardes réelles du projet Switch (`build/backups`, jamais publiées).

Outils d'essai employés :

- `SAVAGEWIND_TEST_WARP=plateau` pour l'essai à 3 (tout le monde hors de la Créature) ;
- les appuis scriptés par défaut sur l'écran titre ;
- l'arrêt puis le redémarrage d'une instance (`-RestartAt`).

Aucun PV, drapeau ni objet n'a été modifié à la main.

## Essai g4-rudania1 (2 instances, sans téléportation)

| Instance | Sauvegarde | État |
|---|---|---|
| J1 (hôte) | `nab11-casque/j1_coop3.sav` | Rudania libérée, réceptacle et Prodige Goron obtenus |
| J2 | `rdn19-avant-fleau/j2_coop0_game_data.sav` | dans Rudania (`MainFieldDungeon/RemainsFire`), Fléau non vaincu |

Constaté dans les journaux :

- **Identités et parties.** Chaque instance crée son identifiant (32 chiffres hexadécimaux) et le garde. Elles s'envoient un « hello ». Chaque profil de sauvegarde reçoit un identifiant de partie (`<sauvegardes>/seamless/normal/playthrough.txt`).
- **Amorçage du journal.** J1 inscrit `Clear_RemainsFire`, présent dans sa sauvegarde, dans son journal (« in our save, not in the journal yet »).
- **Rattrapage chez J2.** J2 reçoit le journal et applique `Clear_RemainsFire` (« caught up »). Le jeu de J2 réagit alors seul en posant `Fire_Relic_Dungeon` et `GoronMini_ImportGem_Ready`. Après le délai de calme, J2 reçoit `Obj_HeroSoul_Goron` (poche 0 → 1) et `Find_4Relic_1stClear`.
- **Réceptacle de J2.** Il n'est pas donné : J2 est dans Rudania, où son propre réceptacle peut encore l'attendre. C'est la règle voulue.
- **Redémarrage de J2 à 141 s.** J2 garde le même identifiant (`identity: f305…` relu). Sa sauvegarde est plus ancienne que la progression, donc la restauration du journal repose `Clear_RemainsFire` et ses suites, puis redonne la capacité.
- **Défaut trouvé.** J2 revient dans un autre emplacement réseau (2) alors que l'ancien (1) reste listé 30 s. La protection contre les doublons a pris J2 pour un doublon et refusé ses entrées.
- **Correction.** Le dernier « hello » garde l'identité ; c'est l'ancien emplacement qui n'est plus cru (`seamless_identity.inc`).

## Essai g4-rudania3p (3 instances, téléportation sur le Plateau, redémarrage de J2)

| Instance | Sauvegarde |
|---|---|
| J1 (hôte) | `nab11-casque/j1_coop3.sav` (Rudania libérée) |
| J2 | `rdn19-avant-fleau/j2_coop0_game_data.sav` (avant le Fléau) |
| J3 | `rdn19-avant-fleau/j1_coop3_game_data.sav` (avant le Fléau, autre sauvegarde) |

Constaté :

- **Rattrapage et récompenses de J2 et J3.** Les deux rattrapent `Clear_RemainsFire`. Ils reçoivent chacun la capacité de Daruk (poche 0 → 1), un réceptacle (cœurs max 16 → 20 quarts) et `Find_4Relic_1stClear`.
- **Rien en double chez J1.** J1 ne reçoit rien : il avait déjà les deux récompenses.
- **Capture.** Elle est prise chez J3 après la récompense ([image](2026-12-20_g4-j3-receptacle-prodige.png)). On y voit 5 cœurs (4 au départ) et l'icône de la Protection de Daruk (×3).
- **Reconnexion de J2.** J2 redémarre et revient comme joueur 3. L'hôte voit le même identifiant que l'ancien joueur 2. Il l'écrit au journal (« a reconnect in a new slot ») et retire sa confiance à l'ancien emplacement. Le journal de J2 restaure ensuite la progression manquante, puis la capacité et le réceptacle.
- **Journal du réceptacle.** Il lisait la valeur une image trop tôt (« 16 -> 16 »). Le jeu, lui, avait bien appliqué la valeur, comme le montre la capture. Le journal relit désormais la valeur à la seconde suivante.

## Niveau de validation

| Élément | Niveau |
|---|---|
| Identifiant durable, conservé au redémarrage, transmis par « hello », roster | testé en jeu (instances locales) |
| Reconnexion dans un autre emplacement réseau | testé en jeu après correction (g4-rudania3p) |
| Identifiant de partie par profil et journaux Normal / Expert séparés | Normal testé en jeu ; Expert compilé, non testé (aucune sauvegarde en mode Expert) |
| Refus des entrées d'un joueur dans l'autre mode | compilé et testé en unitaire, non testé en jeu |
| Capacité du Prodige et réceptacle pour un joueur éloigné ou absent | testé en jeu (Rudania, 2 joueurs sur 3) |
| Réceptacle personnel quand les deux joueurs sont dans la Créature | compilé (drapeau du réceptacle non partagé), non testé en jeu |
| Conservation après une sauvegarde du jeu puis un rechargement | non testé ici ; les cœurs passent par le setter du jeu, que l'amont a vérifié persistant (STAMSAVE) |
| Victoire collective (G5) pour un joueur éloigné ou déconnecté | compilé, non testé en jeu (il faut gagner le combat final) |

## Non fait dans ces essais

- Les autres Créatures divines.
- La libération jouée en direct : ici, elle était déjà dans la sauvegarde de J1.
- Les essais sur plusieurs PC, réservés à Dorian.
