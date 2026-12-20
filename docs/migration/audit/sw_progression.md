# Audit (lecture seule) — Savage Wind Co-op 0.6.9.5 : progression, histoire, sauvegardes, inventaire

Source : sous-agent natif (Explore/Sonnet), 2026-12-20, commit f3823dd. Les chemins sont relatifs à `runtime/coop/`. Rien n'a été exécuté.

## Drapeaux
- Pas de copie maître : chaque joueur détecte ses propres changements. `world_flags()` compare tous les booléens 4 fois par seconde (`enemies_frame.inc:17-62`).
- Seuls les drapeaux qui passent à 1 et figurent dans la liste `named[]` sont envoyés (`EV_WORLD`). À l'écriture, `GameDataMgr::setBool` contourne la permission (`gate.inc:135-153`).
- La liste `named[]` est une liste blanche (`world.inc:224-389`). Elle contient :
  - sanctuaires, tours, `Clear_Remains*` et les drapeaux des créatures (Enter, Access_AllTerminal, Appear/Die_PGanon) ;
  - 43 drapeaux `quest_deps` et environ 150 familles de quêtes ;
  - runes, souvenirs, château, `coop_quests.txt` ;
  - les acteurs placés, ajoutés lorsqu'ils sont vus à proximité.
- `GameClear` et `IsGanonLiving` ne sont volontairement pas partagés (`castle.inc:17`).
- Portée de diffusion :
  - par défaut, même zone dans un rayon de 40 m (120 m pour les Koroks et les coffres) ;
  - sanctuaire, créature ou château entier selon le lieu ;
  - partout seulement si « Shared progression » est activé (option de l'hôte, désactivée par défaut).
- Shared progression partage aussi les PV max et l'endurance (par alignement sur le plus haut), la sacoche de Hestu, les marqueurs, les points de voyage et les runes de niveau 2.
- Rattrapage à l'arrivée d'un joueur (`sinv_start_prog_snapshot`, `sharedinv.inc:1346-1382`) :
  - il couvre sanctuaires, tours, lieux, points de voyage, `Clear_Remains`, cœurs et endurance ;
  - il ne couvre **pas** les quêtes, l'histoire ni les runes. Le code le reconnaît : « Steps done while not connected are not caught up » (`world.inc:171`) ;
  - s'y ajoutent `orbcatch`, le rejeu des ennemis tués, la réannonce des terminaux d'une créature et `RELOADSYNC`, gardé en mémoire seulement.

## Histoire
| Partie | État |
|---|---|
| Plateau, paravoile, runes | Partagés. |
| Créatures divines | Entrée, terminaux, compteur recalculé et Fléau (cinématique et ennemi partagé) sont couverts. |
| Réceptacle de cœur et pouvoir de Prodige | Pas de code dédié : non vérifié. |
| Château, Ganon, Bête | Couverts, avec un rattrapage `castle_catch_up`. |
| Épée de légende, arc de lumière | Gardés par joueur. |
| Générique, GameClear, sauvegarde étoilée | Chaque jeu gère les siens. La sauvegarde étoilée n'est pas gérée. |

## Objets de quête et doublons
- Les conversations `Talk*` ne sont jamais partagées. La récompense est transmise ainsi :
  - le drapeau est envoyé ;
  - les objets gagnés pendant les 6 secondes suivantes partent en `EV_ITEM` ;
  - le destinataire ne les reçoit pas s'il a déjà le drapeau (correctif #144, test `test_coop_share_idempotency.c`).
- Gardes complémentaires : `QUESTTAKE` (rend l'objet repris), `QUESTBUSY`, `CHESTBOTH`, filtre des orbes.
- Faiblesses :
  - cette fenêtre d'acquisition de 6 s peut attribuer un objet à la mauvaise récompense ;
  - un joueur qui arrive en retard ne reçoit pas les objets ;
  - deux joueurs qui terminent une quête en même temps reçoivent chacun la récompense de leur propre jeu.

## Inventaire
- Inventaire partagé : option de l'hôte, désactivée par défaut. Il transmet des écarts de quantité par nom, avec alignement sur le plus haut à l'arrivée. Il exclut plats, objets clés, Épée de légende et arc de lumière.
- Rubis partagés : option.
- Don direct entre joueurs : uniquement les plats (`dishgive.inc`, à moins de 10 m). Le reste passe par des objets lâchés au sol.
- **Durabilité et bonus perdus** (`CHANGELOG.md:1058`, `drops.inc:31`). Aucune gestion de l'inventaire plein.
- Après une déconnexion, seul l'alignement sur le plus haut s'applique : pas de réconciliation à la baisse.

## Sauvegardes
- Le coop utilise sa propre copie de la sauvegarde.
- « Host saves for everyone » (option) : chaque invité sauvegarde et charge en même temps que l'hôte, dans sa propre sauvegarde. Rien n'est copié entre PC.
- Sauvegarde étoilée : rien.

## Boss
- Une seule barre de vie par HashId : `life = start − own − peer`.
- Les drapeaux de mort sont partagés, donc la victoire est collective.
- Le butin revient au jeu qui contrôle l'ennemi, avec 2 joueurs seulement.
- Réceptacle et pouvoir de Prodige : non vérifiés.

## Manques (objectif seamless)
1. Rattrapage des quêtes et de l'histoire pour les arrivées tardives et les reconnexions. Notre système d'étapes collectives répond exactement à ce besoin.
2. Progression collective à distance seulement avec Shared progression ; sinon limitée à 40 m.
3. Objets de quête transmis seulement en direct : perdus si l'événement manque. La solution est un journal persistant (notre SQLite).
4. Doublons possibles : quêtes simultanées, drapeaux hors liste, fenêtre de 6 s.
5. Réceptacle et pouvoir de Prodige par créature : aucun code.
6. Fin du jeu : GameClear, générique et sauvegarde étoilée pour un joueur éloigné.
7. Fidélité de l'inventaire : durabilité, bonus, inventaire plein, échanges hors plats. Notre système de transactions y répond.
8. État de session non persistant (`RELOADSYNC`, `SESSIONKILLS`).
9. Systèmes propres à chaque joueur (dialogues, mini-jeux) : branches d'histoire possiblement divergentes.
