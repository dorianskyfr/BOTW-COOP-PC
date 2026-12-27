# Coupure réseau pendant un combat (27 décembre 2026)

Niveau E assisté : vrais jeux sur **un seul PC**, ligne lente simulée (60 ms par sens, 15 ms de variation, 1 % de pertes), coupée
environ 20 s puis rendue. Points préparés, coups et drapeaux donnés par commande. Version non publiée après la 1.0.0-rc.1.

## Ennemi vaincu pendant la coupure, trois joueurs

| Qui le bat pendant la coupure | Ennemi | Après le retour |
|---|---|---|
| l'invité seul | Hinox endormi (5 essais) | mort chez les trois en 5 à 10 s, sauf une fois (voir plus bas) |
| l'hôte seul | Bokoblin du plateau | mort chez les trois en 5 s |
| l'hôte et un invité, chacun dans son jeu | Bokoblin du plateau | mort chez les trois en 5 s |
| l'invité seul | Bokoblin loin des joueurs, pas encore activé | drapeau reçu chez tous ; il doit mourir quand on s'en approche (pas vérifié ici) |

Aucun n'est revenu. Le butin de l'hôte seul est resté unique. Les petits ennemis créés la nuit par le jeu sont retirés chez les autres
pendant la coupure et recréés au retour.

## Défaut trouvé : un Hinox à 0 de vie qui dort

Essai s139 : le Hinox est mort chez deux joueurs. Chez le troisième, il dormait encore à 0 de vie plus de trois minutes après.

- Cause : la copie du troisième commence à mourir (`SleepDie`). Le joueur qui gère l'ennemi est mort une fraction de seconde plus
  tard, et sa dernière animation reçue (`Sleep`) est jouée par-dessus. La mort est arrêtée pour de bon.
- Correction (`OWNDEATH`) : une copie qui a commencé à mourir garde son animation de mort.
- Vérifié : trois essais avec la règle, elle a agi dans deux, le Hinox est mort chez les trois joueurs à chaque fois. Test
  automatique : `tests/test_seamless_owndeath.c`. `SAVAGEWIND_COOP_OWNDEATH=0` retire la règle.
- Une première correction (redonner un coup à l'ennemi) visait la mauvaise cause ; elle a été retirée.

## Ombre du vent du château, deux joueurs

L'invité continue seul pendant la coupure (deux essais). Quatre secondes après le retour, la vie est la même chez les deux et chaque
coup compte une fois : 1800 et 1800, puis 1849 et 1849. La scène de mi-vie est jouée chez les deux. L'Ombre est battue au total des
coups (1048 + 952 = 2000), puis Ganon arrive à 5000/5000 dans les deux jeux, avec trois Créatures libérées (drapeaux par commande).

## Ganon, deux joueurs, quatre Créatures libérées

Vrais tirs à l'arc des deux joueurs (essai s153). Coupure de 20 s à 3600 de vie : l'invité continue seul et descend à 3300 dans son
jeu. Quatre secondes après le retour, 3150 chez les deux, sans coup perdu ni compté deux fois. Le combat s'est arrêté à 2850 : Ganon
passe en armure et le pilote automatique ne sait pas la percer. Il ne montre donc pas une victoire.

## Défauts trouvés : l'Ombre après une mort contre Ganon

Un joueur qui meurt contre Ganon recharge et repasse par la salle de l'Ombre, déjà battue à deux.

1. L'Ombre était de nouveau là (essai s149). Le drapeau « battue » du partenaire revenait en premier, et le mod n'ajoutait plus
   celui de la scène ; le jeu veut les deux. Corrigé (`CASTLERESUME`).
2. Elle tombait à 0 de vie pendant la scène d'arrivée, le jeu refusait sa scène de mort, et elle restait debout pour de bon. Plus
   aucun accès à Ganon. Corrigé (`BOSSEND`) : libre et à 0 de vie depuis 6 s, sa scène de mort est lancée ; un refus est réessayé.
3. La scène de mort et l'arrivée de Ganon étaient jouées deux fois quand l'Ombre tombait dans les deux jeux. Corrigé (`BOSSEND`) :
   notre propre scène passe avant celle du partenaire.

| Essai | Résultat |
|---|---|
| s150, corrections actives, l'invité meurt contre Ganon et revient | Ombre passée, Ganon à 5000/5000 chez les deux ; une seule scène de mort par jeu |
| s152, `CASTLERESUME=0` pour forcer le cas 2 | l'Ombre tombe à 0 pendant la scène d'arrivée ; sa scène de mort part seule, puis Ganon arrive |

L'Ombre a été abattue par commande dans ces deux essais, et l'autre joueur mis à l'étage par commande : ils montrent le retour après
une mort, pas une victoire. Les Ombres du DLC ont d'autres scènes de mort et ne sont pas couvertes par `BOSSEND`. Tests automatiques :
`tests/test_seamless_castle.c`, `tests/test_seamless_bossend.c`. Relecture indépendante faite ; ses deux remarques sont corrigées.
