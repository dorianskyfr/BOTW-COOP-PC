# Ombre d'eau de Ganon vaincue sur PC (Sprints 5 et 6)

Niveau : **E** (test en jeu assisté, deux instances locales sur un seul PC, RTX 3070, boucle locale).

Le Fléau a été vaincu sur PC. Ont été vérifiés : la victoire commune, un réceptacle pour chaque joueur, l'unité
centrale, la libération, la Prière de Mipha, la sauvegarde et le rechargement.

## Préparation et interventions

- Run `s5-ruta-fleau3`. J1 est l'hôte, J2 l'invité. Les deux partent du point de contrôle Switch `ruta-ombre-arc` :
  l'autosauvegarde du début du combat, avant tout dégât au Fléau.
- Interventions documentées :
  - `give Animal_Insect_F` (fées) pour J1, qui n'a que 3 ou 4 cœurs ;
  - téléportations assistées près du boss, puis sur la plateforme de la phase 2 ;
  - l'outil `tools/seamless/pilot/blight_bow.py`, qui vise et tire.
- Aucune écriture des PV, des drapeaux ni des récompenses. Les dégâts et la victoire sont ceux du jeu.

## Déroulé

| Point | Résultat |
|---|---|
| Phase 1 (sprint 5) : corps à corps de J1 et une flèche bombe | 800 → 337 |
| Dégâts conservés après les game over de J1 et de J2 (`own 463`) | Oui, le combat reprend à 337/800 |
| J2 entre dans l'arène et reçoit le boss à 337/800 (`theirs 463`) | Oui |
| Scène de phase 2 (`Demo712_3`) | Partagée au sprint 5. Au sprint 6, J2 était à 60 m, la scène n'a pas été forcée chez lui. |
| Phase 2, J1 seul sur la plateforme (13,35 ; 6,08 ; −28,35) | 8 flèches en 48 s, 3 touchées : 337 → 136 → 79 → 0 |
| Coup final | Un seul, porté par J1 (`died here (we run it)`) |
| Mort chez J2, qui n'a pas combattu, à 47 m dans la Créature | `the partner's killing hit`, scène `Demo712_3 / Die` lancée chez J2 |
| Scène de victoire `Demo121_0` | Jouée chez les deux joueurs, synchronisée |
| Réceptacle | Ramassé séparément par chacun : 4 → 5 cœurs chacun, un seul chacun |
| J2 choisit **Annuler** à l'unité centrale | Rien n'est activé ni envoyé à J1 |
| J1 active l'unité centrale | Libération chez J1 : scène de Mipha, Domaine Zora, Prière de Mipha |
| J2, resté dans la Créature | Reçoit `Clear_RemainsWater`, `Water_Relic_Step5`, `Obj_HeroSoul_Zora` (0 → 1). Il reste sur place (« Seamless: we stay »). |
| J2 active ensuite l'unité, déjà libérée par J1 | Sa propre scène de libération, sortie vers le Domaine Zora, aucun doublon (`Obj_HeroSoul_Zora` 1, réceptacles inchangés) |
| `Find_4Relic_*Clear` | `1stClear` seul chez chacun |
| Sauvegarde `coop sv save 5` | Les deux sauvegardes ont les mêmes valeurs (tableau ci-dessous) |
| Rechargement des deux sauvegardes | Domaine Zora, 5 cœurs, Mipha ×1 chez les deux |

| Valeur (lue par `tools/seamless/pilot/save_flags.py`) | J1 | J2 |
|---|---|---|
| `Die_PGanonWater`, `Clear_RemainsWater`, `Water_Relic_Step5`, `IsGet_App_WaterRelic` | 1 | 1 |
| `Find_4Relic_1stClear` / `2ndClear` | 1 / 0 | 1 / 0 |
| `MaxHartValue` | 20 | 20 |

Images :
- ![Tir de phase 2](2026-12-21_ombre-eau-tir.png)
- ![Réceptacle de J1](2026-12-21_ombre-eau-receptacle-j1.png)
- ![Unité activée par J1, vue de J2](2026-12-21_ombre-eau-unite-j2.png)
- ![Prière de Mipha chez J1](2026-12-21_ombre-eau-mipha-j1.png)
- ![Rechargement de J2](2026-12-21_ombre-eau-rechargement-j2.png)

## Diagnostic du blocage de la phase 2 (sprint 5)

C'était un problème de **pilotage**, pas de synchronisation :
- Au sprint 5, J1 restait à 1 cœur sous les attaques. Il était interrompu en permanence et le tir ne partait pas.
- Après un rechargement, avec 4 cœurs et des fées, l'arc se bande normalement. Le pouch baisse à chaque tir.
- L'ancien pilote visait la position statique de l'acteur. `blight_bow.py` vise la position réelle, lue dans la
  matrice de l'acteur (ligne `runs here ... at`), puis :
  - il ne tire pas pendant `Throw_Ice_Bullet` et `Chemical_Attack` ;
  - il vérifie que chaque flèche quitte le pouch ;
  - il ramène Link sur la plateforme quand il glisse dans l'eau.
- Aucun usage de Cryonis ni de Cinétis n'a été nécessaire.

## Corrections confirmées en jeu

- `gate.inc` : quand J1 a quitté la Créature, J2 est resté sur place (« Seamless: we stay »).
- `story.inc` : la réponse « occupé » après 5 s n'a pas eu l'occasion de servir dans cet essai. Elle reste au niveau
  C et A.

## Limites

- Joueur absent, déconnecté ou reconnecté pendant le combat : non testé.
- Effet en combat de la Prière de Mipha : non testé.
- Deux instances sur la même machine. Aucun essai en LAN ou en VPN.
