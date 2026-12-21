# Ombre de vent sur PC : vaincue à deux instances (sprints 6 et 7)

Niveau : **E** (test en jeu assisté, deux instances locales sur un seul PC, RTX 3070). Ni LAN, ni VPN, ni plusieurs PC.

## Préparation et interventions documentées

- Point Switch `medoh-fleau-arc` pour J1 et J2 : Medoh avant le Fléau, arcs de Lynel ×3, flèches. Ce point a été préparé
  sur Switch, sans écriture de PV ni de drapeau.
- Interventions de pilotage :
  - `give Animal_Insect_F 15` (fées) pour chaque joueur, après le game over de J1 (3 cœurs) ;
  - téléportations : vers l'unité centrale (A démarre le combat), vers les postes de tir J1 (0 ; 17,8 ; 4) et
    J2 (10 ; 17,8 ; 10), à côté du réceptacle, puis devant l'unité ;
  - pilote `tools/seamless/pilot/blight_bow.py`, avec `BLIGHT_BOSS=Enemy_SiteBoss_Bow`,
    `BLIGHT_ARROW=NormalArrow` et une visée relevée de 8 m ;
  - A pour « Recommencer » après le game over, A pour les dialogues.
- Aucune écriture de PV, de drapeau ou de récompense.

## Sprint 6 : deux défauts

1. **PV divergents après un chargement** (`coop sv load` pendant le combat) : 800 → 750 chez J1, 400 → 350 chez J2.
   Corrigé par `BOSSKEEPHP` (voir plus bas).
2. **Fléau figé quand l'invité le fait tourner** (run `s6-medoh3`) :
   - l'IA du boss changeait de main selon la distance, les coups et les règles de combat ;
   - le boss est resté en `Wait` à (29,3 ; 16,6 ; −1,5) ;
   - 49 tirs n'ont donné aucune touche.

## Sprint 7 : autorité stable des boss (BOSSLOCK)

`enemy_owner` (`runtime/coop/enemies.inc`), pour un Fléau ou Ganon (`shared_boss_name`, hors pièces `_R`, `_ChildDevice`
et `_Attention`) :

- **Côté hôte**, un seul joueur fait tourner le boss pendant tout le combat. Les règles de passage de main (coup,
  proximité, combat, alerte, perte de cible, distance) ne s'appliquent plus.
- **Premier porteur** : l'hôte, sauf si seule la copie de l'invité a un corps et envoie sa position.
- **Migration**, seulement dans trois cas :
  - l'invité porteur est indisponible plus de 5 s (déconnexion, zone quittée, rechargement) ;
  - la copie de l'hôte a disparu un moment (game over, sortie de zone) pendant que l'invité le faisait tourner ;
    l'invité le garde, et le retour de l'hôte ne le reprend pas ;
  - le porteur n'envoie plus de position (règle existante).
- **Côté invité**, un boss que l'hôte fait tourner reste suivi pendant un trou de paquets de 5 s au plus. On évite
  ainsi deux IA en même temps.
- Pour désactiver : `SAVAGEWIND_COOP_BOSSLOCK=0`. Les ennemis ordinaires gardent leurs règles.
- PV, phase et événements ne changent pas de mécanisme : dégâts cumulés `own` et `theirs`, scènes partagées.

## Run `s7-medoh1` : déroulé

1. J1 (hôte) démarre le combat. Le journal indique `run by the host for the fight (BOSSLOCK)`, et le boss attaque
   (`Attack_Chemical_Wind`, `Warp`).
2. J2 voit la scène d'ouverture en retard. Pendant ce temps, J1 meurt (3 cœurs) et le jeu le relance par
   « Recommencer ». Le boss passe une seule fois à J2 (`run by the guest`), qui le fait tourner **sans figeage** :
   `Attack_Normal`, `Reflector_Appear`, `Avoid`, `Attack_Chemical_Wind_Double`.
3. Les deux joueurs tirent :
   - J1 : 16 tirs, 11 touches ;
   - J2 : 14 tirs, 8 touches.
   Le boss descend de 800 à 0 en environ 90 s après la relance, avec une phase 2 à 400.
4. Dégâts finaux : J1 450 et J2 350, soit 800. Un seul coup final : chez l'hôte `died here (we run it)`, chez J2
   `the partner's killing hit`. La scène `Demo712_0 / Die` est partagée (« it started there too »).
5. Migrations du boss principal sur tout le run :
   - l'hôte au départ ;
   - l'invité après le game over de l'hôte ;
   - l'hôte après la mort, quand la copie de l'invité ne tournait plus.

   Dans `s6-medoh3`, le boss changeait de main en continu.
6. Réceptacles individuels :
   - J1 en prend un, puis passe de 4 à 5 cœurs ;
   - le réceptacle de J2 reste en place chez lui. J2 le prend avec son propre message, puis passe à 5 cœurs.
7. Libération :
   - J1 active l'unité centrale ;
   - J2 reçoit `Clear_RemainsWind`, `Wind_Relic_Dungeon` et la scène `Demo044_0` ;
   - devant la question de l'unité, J2 répond « Annuler ». Il reste libre dans Medoh, avec l'unité devenue bleue et
     l'« Objectif mis à jour » ;
   - J1 sort, voit l'atterrissage et Revali, et reçoit `Obj_HeroSoul_Rito 1` ;
   - J2 reçoit `Obj_HeroSoul_Rito` de 0 à 1 (`seamless reward: Wind freed`). Une seule Rafale chacun.
8. Sauvegardes : `coop sv save 5` pour les deux joueurs. La lecture par `save_flags.py` (`SAVE_FLAGS_BEAST=Wind`)
   donne, pour les deux, des valeurs identiques :
   - `Die_PGanonWind=1`, `Clear_RemainsWind=1`, `Wind_Relic_Dungeon=1` ;
   - `IsGet_Obj_HeroSoul_Rito=1`, `MaxHartValue` de 16 à 20 ;
   - `Find_4Relic_1stClear=1` seulement.
9. Rechargement de J2 (`coop sv load 5`) :
   - 5 cœurs, la Rafale ×3 dans le HUD, `Obj_HeroSoul_Rito 1` ;
   - le journal indique `keeps its damage (… BOSSKEEPHP)` : le chemin BOSSKEEPHP s'est exécuté en jeu au chargement.
10. Rafale de Revali utilisée en vrai par J2 (maintien de X) : de 3 m à 21,5 m de hauteur, esprit de Revali visible.

Captures : [combat J2](2026-12-21_ombre-vent-combat-j2.png),
[après la victoire J1](2026-12-21_ombre-vent-apres-j1.png),
[réceptacle J1](2026-12-21_ombre-vent-receptacle-j1.png),
[réceptacle J2](2026-12-21_ombre-vent-receptacle-j2.png),
[unité J2 après Annuler](2026-12-21_ombre-vent-unite-j2.png),
[Rafale J2](2026-12-21_ombre-vent-rafale-j2.png).

## Limites et points ouverts

- BOSSKEEPHP n'a pas encore été vérifié par un chargement **pendant** le combat, avec comparaison des PV des deux côtés.
  Le chargement fait après la victoire l'a seulement exercé.
- Pièce `Enemy_SiteBoss_Bow_R` : elle change encore de main (4 essais refusés par la règle « sent no position »). Elle
  est hors BOSSLOCK, et cela n'a pas eu d'effet visible.
- Après la scène de mort, une copie du boss est rattachée avec 1 PV, puis passe à 0 par les dégâts partagés. Les deux
  joueurs avaient déjà joué la mort, et cela n'a pas eu d'effet visible.
- Le pilote ouvre le menu rapide des arcs (ZR puis → maintenu, puis le stick), comme l'indique le tutoriel du jeu après
  plusieurs tirs ratés. Aucun arc ne s'est cassé pendant ce run, donc ce chemin n'est pas encore éprouvé.
- Tests à trois joueurs ou plus, joueur absent, et reconnexion pendant le combat : non faits.
