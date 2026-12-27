# Ganon selon les Créatures divines libérées (27 décembre 2026)

Niveau E assisté : deux instances sur un PC, points préparés, manettes pilotées par script. Les drapeaux des Créatures sont
**posés par commande** avant l'entrée. Aucune vie ni victoire écrite. Version non publiée après la bêta 12.

## Vu en jeu

| Essai | Créatures | Vie de Ganon chez l'hôte / l'invité | Résultat |
|---|---|---|---|
| s53 (relevé de l'Ombre de foudre) | aucune | 8000 / 8000 | les Ombres d'abord, puis Ganon |
| s61 | les quatre, chez les deux | 4000 / 4000 | aucune Ombre, les quatre attaques des Prodiges jouées chez chacun, vie réduite de moitié **une seule fois** |
| s62, s63, s64 : coopération libre | quatre chez l'hôte, aucune chez l'invité | 4000 / 8000 | dégâts des deux additionnés exactement dans chaque jeu ; l'hôte bat son Ganon et passe à la Bête du Fléau, celui de l'invité garde le reste de sa vie |
| s65 : scène de mi-vie non partagée, puis hôte coupé | les quatre, chez les deux | 4000 / 4000 | l'invité reprend le combat, le jeu joue lui-même la scène, Ganon attaque |

En coopération libre chacun a son histoire : l'invité finit donc son propre Ganon, seul ou avec l'hôte s'il revient. C'est
la règle du mode. Dans le mode partagé, la libération est commune et les deux vies sont les mêmes.

## Défaut trouvé : Ganon figé

Essai s62. Ganon meurt chez l'hôte au moment où celui de l'invité passe sous la moitié (3974 sur 8000). L'invité reprend
le combat, et Ganon reste debout sans bouger, **plus de dix minutes**, insensible aux coups.

- Cause, lue dans les données du jeu : le coup qui franchit la moitié est une action « gros dégât, attente de la scène »,
  et l'IA lance alors une scène (`Demo717_0`). La copie de l'invité avait franchi ce seuil avec son IA coupée. Ensuite,
  l'IA a pris le coup de réveil du mod pour ce coup-là et attendait une scène que personne ne lançait.
- Les Ombres (Créatures, château, DLC) ont la même règle, avec `Demo712_*` et `Demo620_*`.
- Correction : si le boss a franchi la moitié sur cette copie, n'a pas eu sa scène et reste 6 s dans l'animation
  d'attente, le mod lance la scène prévue par le jeu. Un joueur qui l'a déjà vue ne la revoit pas.
- Vérifié : lancée à la main sur le Ganon figé, cette scène l'a remis en combat (il a ensuite tué l'invité). Test automatique :
  `tests/test_seamless_half.c`. **Le déclenchement automatique n'a pas été vu en jeu** : le blocage n'est pas revenu dans
  les trois essais suivants, où le jeu a joué la scène ou continué le combat de lui-même.

`SAVAGEWIND_COOP_HALFSCENE=0` retire la règle. Une relecture indépendante a trouvé quatre défauts dans la première
version (scène rejouée à tort, joueur à terre ou loin, mauvais boss choisi) ; ils sont corrigés et testés.

## Limites

- Une, deux ou trois Créatures : pas joué. Le jeu les traite une par une, avec les mêmes drapeaux.
- Pas d'essai entre deux maisons, ni à trois joueurs.
