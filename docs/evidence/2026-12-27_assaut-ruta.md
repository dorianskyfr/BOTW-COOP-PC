# Assaut extérieur de Vah Ruta à deux — 27 décembre 2026

Deux jeux sur un seul PC, moteur 1.9.0, réseau local. Ce n'est pas un essai entre deux maisons.

Interventions des outils : sauvegarde préparée (20 cœurs, armure zora), 40 flèches électriques données, heure mise à 11 h, placement au
quai, vie remise au maximum pendant le combat pour que le pilote ait le temps de jouer. Pour l'essai de la chute, la vie de l'invité est
au contraire baissée à un quart de cœur.
Tout le reste est joué par les commandes de la manette, pilotées par un script : dialogue, glace, cascades, visée, flèches. Dans les
essais retenus (s73 et s75), aucune orbe et aucun drapeau de victoire n'est posé par les outils.

## Trois défauts trouvés

| Défaut vu en jeu | Cause | Correction |
|---|---|---|
| Chacun devait éteindre ses quatre orbes | une flèche ne comptait que dans le jeu du tireur | ORBSYNC, ci-dessous |
| Un joueur tombé ne trouvait plus Sidon au quai et ne pouvait plus repartir | l'étape `Water_Relic_Step2`, que le jeu efface quand on quitte l'assaut, revenait du partenaire | cette étape reste propre à chacun ; une partie déjà bloquée est réparée |
| Un joueur jeté à l'eau ne pouvait plus remonter : son Sidon était à 270 m, ou collé à lui | Sidon au combat (`Npc_Zora030`) était pris pour un villageois commun et placé sur celui de l'autre | chacun garde son compagnon. Riju (Naboris) était prise aussi : même correction, et Teba (Medoh) par la même règle |

## Les orbes (ORBSYNC)

- Premier essai : poser chez l'autre le drapeau de l'orbe éteinte. Les quatre orbes étaient comptées des deux côtés, mais Ruta continuait
  ses vagues de glace sans fin. Elle ne lit ces drapeaux qu'au début du combat ; ensuite elle compte les messages de ses orbes.
- Version retenue : l'orbe encore allumée chez l'autre répond « oui, une flèche électrique » à la question que le jeu lui pose à chaque
  image. Elle s'éteint par le chemin du jeu : aspect, drapeau, message. Le jeu termine l'assaut lui-même après la quatrième.
- Si le code du jeu ne permet pas cette interception, chacun garde ses orbes, comme avant.
- `SAVAGEWIND_COOP_ORBSYNC=0` : comme avant. Tests : `tests/test_seamless_orbs.c`, `tests/test_seamless_ownflags.c`,
  `tests/test_seamless_companions.c`.

## Après

| Moment | Hôte | Invité |
|---|---|---|
| Dialogue de Sidon, invitation, cinématique | ensemble | ensemble |
| L'invité éteint l'orbe 3, l'hôte les orbes 2, 1 et 4 (s73) | éteintes | éteintes |
| Fin de l'assaut (`Demo344_1`) | jouée | jouée, une seconde après |
| Entrée dans Ruta | oui | oui |
| L'invité est jeté à l'eau (s75) | | son Sidon reste à côté de lui et le reprend |
| L'invité meurt, revient, parle seul à Sidon pendant que l'hôte se bat (s75) | combat non interrompu | repart à l'assaut |
| Orbes éteintes avant son retour (trois) | | éteintes chez lui en quelques secondes |
| L'invité éteint la dernière (s75) | fin jouée | fin jouée en même temps |

## Limites

- Trois joueurs et plus : règles testées automatiquement (2 à 8), non joué.
- Medoh : la règle du compagnon est la même, l'assaut avec Teba n'a pas été rejoué. Naboris non plus depuis cette correction.
- Linux : l'interception n'existe pas, les orbes y restent propres à chacun.
- Chaque jeu garde ses blocs de glace.
