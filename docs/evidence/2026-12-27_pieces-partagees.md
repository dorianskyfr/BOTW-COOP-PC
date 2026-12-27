# Énigmes à plusieurs pièces — 27 décembre 2026

Deux jeux sur un seul PC, moteur 1.9.0, réseau local. Ce n'est pas un essai entre deux maisons.

**Essai assisté.** Les quatre joyaux n'ont pas été portés sur leurs socles : leurs drapeaux ont été posés par les outils, deux chez
chaque joueur. Ce qui est vérifié est le partage et la suite que le jeu en tire, pas le transport des objets.

| Moment | Hôte | Invité |
|---|---|---|
| Deux joyaux posés chez chacun, les deux derniers en même temps | quatre comptés | quatre comptés |
| Le jeu termine l'énigme lui-même (`FourJewel_Dungeon`) | oui, après environ une minute | oui, après environ une minute |
| Socle du sanctuaire visible | oui | oui |

Avant, chaque joueur n'avait que ses propres pièces : l'énigme ne se terminait chez aucun des deux.

Limites : les autres énigmes de la même famille (trois géants, sept héroïnes, enfants piafs, monuments zoras, rochers) suivent la même
règle et sont couvertes par `tests/test_seamless_pieces.c`, mais n'ont pas été jouées. Une sauvegarde prise devant Ganon n'applique pas
ces étapes, parce que le jeu y interdit toute sauvegarde ; elles doivent arriver ensuite (non joué).
