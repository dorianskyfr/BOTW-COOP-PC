# Ombre de vent sur PC (sprint 6) : essais partiels et deux défauts

Niveau : **E partiel** (test en jeu assisté, deux instances locales). Le Fléau **n'est pas vaincu** sur PC.

## Préparation

- Point Switch `medoh-fleau-arc` pour J1 et J2 : arcs de Lynel ×3, 200 flèches, préparés sur Switch, sans changement
  de PV ni de drapeau.
- Interventions documentées :
  - `give Animal_Insect_F 15` (fées) ;
  - téléportations vers l'unité centrale (le combat démarre par A sur l'unité) puis vers des postes de tir ;
  - pilote `tools/seamless/pilot/blight_bow.py`, avec `BLIGHT_BOSS=Enemy_SiteBoss_Bow` et `BLIGHT_ARROW=NormalArrow`.

## Ce qui marche

- Le combat démarre sur PC (`Demo155_0`, 800/800).
- Run `s6-medoh2`, l'hôte J1 fait tourner le boss : J1 le descend de 800 à 400 à l'arc. La scène de phase 2
  (`Demo712_0`) est partagée, et J2 voit le boss à 400/800 (`theirs 400`).

## Défaut 1, corrigé (C, A) : PV divergents après le chargement d'une sauvegarde

- J1 a rechargé une sauvegarde (`coop sv load`) pendant le combat.
- Upstream (`SAVELOADHP`) fait oublier les dégâts antérieurs au joueur qui charge, mais pas à son partenaire.
- J1 avait donc le boss à 800 puis 750, alors que J2 le voyait à 400 puis 350.
- Correction `BOSSKEEPHP` (`enemies.inc`, `coop_net.c`) : pour un Fléau ou Ganon, un chargement garde les dégâts,
  comme un game over. Les autres ennemis gardent le comportement upstream. Pour désactiver :
  `SAVAGEWIND_COOP_BOSSKEEPHP=0`.
- Statut : compilé, tests 32/32. **Pas encore vérifié en jeu.**

## Défaut 2, ouvert : Fléau figé quand l'invité le fait tourner

- Run `s6-medoh3` : l'autorité passe à J2 (`the guest runs it now`). Le boss reste en `Wait` pendant plusieurs minutes,
  à la même place (29,3 ; 16,6 ; −1,5).
- 24 tirs de J1 et 25 de J2 partent, sans aucune touche, jusqu'à ce que les arcs cassent.
- Dans `s6-medoh2`, quand l'hôte faisait tourner le boss, celui-ci attaquait (`Attack_Normal`,
  `Attack_Chemical_Wind`) et prenait les dégâts.
- Piste : l'IA d'un Fléau ne doit pas changer de main pendant le combat. Il faut le garder chez le joueur qui l'a
  déclenché, ou chez l'hôte.

## Limites du pilote

- Les arcs se brisent après une dizaine de tirs. Le pilote ne sait pas encore en rééquiper un : le menu rapide → donne
  les armes et ← les boucliers.
- Le point visé doit être relevé d'environ 8 m au-dessus de la racine de l'acteur pour atteindre l'œil.

## Point de reprise pour Dorian

1. Lancer `run_multi.ps1 -Count 2 -Warp '' -Saves '<medoh-fleau-arc j1>;<medoh-fleau-arc j2>'`.
2. J1 parle à l'unité centrale pour démarrer le combat.
3. Les deux joueurs tirent sur l'œil. Il faut 800 PV de dégâts, en équipant un nouvel arc quand l'ancien casse.
4. À vérifier :
   - mort chez les deux joueurs ;
   - réceptacle individuel ;
   - unité centrale, Rafale de Revali ;
   - `coop sv save 5`, puis rechargement.
