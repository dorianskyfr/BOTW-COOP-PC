# Vah Naboris sur PC : cinq terminaux, boss en cours (2026-12-22)

Niveau E **assisté** : deux instances sur un même PC, pilotées par scripts. Essai arrêté avant la fin du combat.

## Constaté
- Orbe portée par un joueur : même position chez l'autre (à 0,1 m près).
- Les deux mini-Gardiens détruits, chaque joueur pose une orbe, le dernier accès s'ouvre chez les deux ; 5 terminaux sur 5 chez les deux, sauvegardés.
- Unité principale activée par J1 : cinématique et barre de vie du boss chez les deux. J1, mort en plein combat, est revenu dans le combat.
- Dégâts partagés : mêmes PV chez les deux de 1200 à 552, puis à 352. Deuxième phase déclenchée chez les deux.
- Deuxième phase : pilier métallique saisi à Magnésis et tenu contre le boss, touché par sa propre foudre : 552 → 352 PV et boss à terre.

## Non prouvé
- Victoire, réceptacles de cœur, libération, Rage d'Urbosa, rechargement après victoire.
- Assaut extérieur avec Riju et les quatre points faibles, sur PC.
- Reprise, par le joueur restant, d'un objet laissé par un joueur qui recharge : codée et compilée, pas rejouée.

## Défaut ouvert
- La tenue isolante (`Armor_046`) ne s'affiche pas sur l'avatar distant : chaque joueur voit l'autre sans vêtements.

## Interventions
Sauvegardes venant de parties Switch, téléportations, dons (durians, fées, flèches, arcs, boucliers, épées royales, tenue isolante), pilotes `orb.py`, `near_bow.py`, `neck_wheels.py`, `thunderblight.py`, `iron_pile.py`. Aucun PV, drapeau ou gain forcé.

## Reprise
Dernier point sauvegardé : cinq terminaux, avant le boss ; le combat est à refaire depuis 1200 PV. Phase 2 : `iron_pile.py`, rune Magnésis choisie. Après le pilier, le boss revient au sol avec une lame électrique : vérifier que l'épée et le bouclier sont toujours équipés, l'épée ne l'était plus chez les deux joueurs.
