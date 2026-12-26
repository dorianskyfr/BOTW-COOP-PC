# 2026-12-26 — Coffres, orbes et doublons

Travail fait après la bêta 11, publié dans la bêta 12. Protocole 246 inchangé.

- **jeu** : deux vrais jeux sur un PC, depuis des points préparés, avec des téléportations de test. Ce n'est ni une partie naturelle, ni un essai entre deux maisons.
- **test** : `tests/test_coop_share_idempotency.c`, le vrai code des partages avec un faux jeu autour. Les tests s2 à s8 échouent sur la bêta 11. Pour s9, chaque correctif a été retiré à son tour : le test échoue à chaque fois.

## Règles

| Réglage | Coffre ouvert par un joueur |
|---|---|
| Normal | Les joueurs proches reçoivent le même contenu et leur coffre s'ouvre. Un joueur éloigné garde le sien, fermé. |
| Inventaire partagé | Un seul contenu pour tous. Le coffre s'ouvre chez tous dans la même zone ou dehors. |
| Coopération libre | Chacun son coffre et son butin. |

## Corrigé

| Problème de la bêta 11 | Effet | Vérifié |
|---|---|---|
| Coffre d'un ami ouvert pendant qu'on est en menu, en scène ou en retour de mort | Coffre ouvert sans son objet dans une sauvegarde faite à ce moment | test ; jeu |
| Ancienne sauvegarde chargée, puis mort | Coffres ouverts sans leur objet | test ; jeu |
| Plus de 512 coffres et étapes dans une session | Les suivants oubliés après une mort, à rouvrir une deuxième fois | test |
| Petite clé de sanctuaire partagée | Clé perdue ou comptée ailleurs après une mort | test |
| Orbe d'un ami reçue dans le sanctuaire | Deux orbes, ou aucune | test ; jeu |
| Objet unique (paravoile, Épée de légende, casque de la foudre, maracas) reçu avant une mort | Perdu | test |
| Coffre ouvert par deux joueurs ensemble avec l'inventaire partagé | Contenu en double | test |
| Partie en solo après la session, puis retour en coop et mort | Anciens coffres et ancien sac remis par-dessus | test, sauf le sac |

Deux revues indépendantes ont relu ces correctifs. Elles ont trouvé quatre puis trois défauts certains dans les correctifs eux-mêmes, tous corrigés avec un test.

## En jeu

| Essai | Résultat |
|---|---|
| L'hôte ouvre, l'invité est en menu | Coffre fermé et lance non reçue pendant le menu, puis les deux arrivent ensemble, une fois |
| Mort de l'invité ensuite | Coffre resté ouvert, lance rendue, une seule |
| Coffre ouvert, sauvegarde plus ancienne chargée, puis mort | Coffre fermé, bouclier absent, puis coffre ouvert normalement : un bouclier |
| Les deux joueurs ouvrent ensemble (23 ms d'écart au plus) | Une lance chacun, pas de blocage |
| Jeu de l'invité figé 31 s pendant l'ouverture, jusqu'à la déconnexion | Au retour : coffre ouvert et un bouclier |
| Ouverture à 150 m | L'invité garde son coffre fermé |
| L'hôte finit le sanctuaire de Dungeon061, l'invité est en menu | Un emblème chacun |

## Pas couvert

- Inventaire partagé, petites clés et partie solo entre deux sessions : tests seulement, pas en jeu.
- Trois joueurs et plus sur un même coffre : tests seulement.
- Avec les rubis partagés, un coffre de rubis ouvert par deux joueurs ensemble compte encore deux fois.
- Au-delà de 256 partages en attente pendant un seul menu, les suivants passent par l'ancien chemin.
- Un vrai réseau coupé (ici, le jeu de l'invité est figé) et une coupure de courant pendant l'écriture d'une sauvegarde.
