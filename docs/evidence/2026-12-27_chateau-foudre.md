# Château : l'Ombre de foudre vaincue à deux (2026-12-27)

Niveau E assisté : deux instances sur un PC, point de contrôle préparé (`ganon-fleau-foudre-isolant`, aucune Créature divine
libérée), manettes pilotées par script, positions et vie du boss lues en mémoire. Aucune vie, aucun drapeau ni aucune récompense écrits.

## Le combat (essai s53)

| Étape | PV du boss | Hôte | Invité |
|---|---|---|---|
| Phase 1, gardes parfaites et coups des deux joueurs, 74 s | 2000 → 956 | 696 | 348 |
| Pilier tenu par Polaris **par l'invité** pendant que l'hôte mène le boss | 956 → 756 | 696 | 548 |
| Pilier tenu par l'hôte | 756 → 556 | 896 | 548 |
| Pilier puis coups sur le boss à terre | 556 → 182 | 1270 | 548 |
| Pilier | 182 → 0 | 1452 | 548 |

- La somme des deux totaux donne 2000 : aucun coup perdu ni compté deux fois.
- La scène de mort passe chez les deux, puis les deux tombent dans l'arène de Ganon (8000 PV, valeur normale sans Créature divine).
- L'hôte meurt deux fois pendant le combat (une chute provoquée, une mort au combat). À chaque fois l'invité reprend le boss avec ses PV,
  et l'hôte revient dans l'arène, boss toujours blessé.
- Les deux meurent ensuite face à Ganon (l'invité par une chute provoquée) : ils reviennent devant Ganon, l'Ombre reste vaincue.

## Défaut trouvé et corrigé : le boss figé

Essai s52 : l'invité menait le combat (l'hôte venait de mourir et de revenir). Il ouvre sa sacoche plus de 5 s : le boss repasse à l'hôte.
Il est resté immobile, sans animation, **9 minutes**, jusqu'à un coup d'épée.

- Cause : la copie de l'hôte avait déjà retrouvé son IA et commençait ses piliers (`Chemical_Attack`, une longue animation). La surveillance
  des animations bloquées (STUCKWAKE) l'a crue coincée et l'a arrêtée, puis a pris l'absence d'animation pour un déblocage.
- Correction : une copie qui joue déjà un mouvement choisi par sa propre IA n'est plus surveillée ; une animation vide n'est plus « libre »,
  le boss reçoit jusqu'à quatre coups sans dégât pour repartir. Test : `test_seamless_stuck_watch` dans `tests/test_coop_enemy_event.c`.
- Rejoué en jeu avec le correctif (s53), même enchaînement et même animation à la bascule : le boss continue ses attaques.

## Limites

- L'Ombre fait une pause tant que le joueur dont le jeu la mène est à plus d'une vingtaine de mètres, même si l'autre est à côté d'elle. Elle
  repart dès qu'il revient. Son IA mesure la distance à son propre Link : tourner sa cible vers le partenaire ne la réveille pas (essayé).
- Le relevé du 26 décembre (« 91 coups sans dégât ») venait du pilotage : bouclier de l'Ombre, puis arme cassée et torche équipée par erreur.
- Pas d'essai entre deux maisons.
