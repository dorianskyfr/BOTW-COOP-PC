# Château : l'Ombre de feu, puis celle de foudre (2026-12-26)

Deux jeux sur un PC, joueurs pilotés, points préparés. Aucun PV de boss ni drapeau de victoire forcé.

- L'Ombre de feu du château est vaincue deux fois par les deux joueurs (2 000 PV à 0). Interventions : 3 puis 8 replacements du joueur
  (`tp`) ; 3 et 2 morts chacun, aucun plantage. Un joueur mort au coup final a rattrapé la victoire.
- **Défaut trouvé dans les bêtas 8 et 9** : après l'Ombre de feu, celle de foudre était sautée, et les joueurs arrivaient devant Ganon. Les
  noms des deux Ombres étaient inversés dans `seamless_castle.inc`. Après correction, la foudre apparaît bien, et une mort y ramène sans
  refaire le feu. Test : `tests/test_seamless_castle.c`.
- (Fait depuis : [2026-12-27](2026-12-27_chateau-foudre.md).) **Non fait** : l'Ombre de foudre n'est pas vaincue. En 170 s de pilotage, 91 coups portés sans dégât. La cause (pilotage ou jeu) n'est
  pas connue. L'Ombre d'eau du château n'est pas essayée jusqu'au bout.
