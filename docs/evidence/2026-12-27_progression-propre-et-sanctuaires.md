# Progression propre à chacun, sanctuaires cachés, cœurs (27 décembre 2026)

Deux instances locales sur un PC (runs `s56` à `s60`), version non publiée après la bêta 12, protocole 246. **Les drapeaux
et les cœurs de ces essais sont posés par les outils de test**, pas gagnés en jouant. Ce relevé vérifie le partage, pas les
quêtes elles-mêmes.

## Méthode

Lecture des données du jeu sur le PC (136 sanctuaires, 15 tours, souvenirs, quêtes), comparée à la liste de ce que le mod
partage. Aucun fichier du jeu n'est ajouté au dépôt, seulement des noms de drapeaux.

## Défauts trouvés et corrigés

| Défaut | Effet | Correction |
|---|---|---|
| L'épreuve de l'Épée finie par l'un comptait pour l'autre | l'autre perdait le pouvoir de l'épée | l'épreuve reste propre à chacun ; un faux « terminé » est retiré |
| Une grande fée réveillée par l'un était partagée, son compteur non | dernier niveau d'armure impossible | chacun réveille les siennes ; compteur réparé |
| Six chasses au trésor du DLC avec les coffres répartis entre joueurs | quête jamais finie | le coffre ouvert compte pour tous |
| 42 drapeaux de sanctuaires cachés jamais partagés | sanctuaire absent chez l'ami, quête pourtant finie | partagés à toute distance, rattrapés après une absence, aussi dans les parties existantes |
| Tours faites pendant une absence | restaient à faire chez l'absent | rattrapées au retour |
| Progression partagée : le réceptacle d'une Bête | compté deux fois | chacun a le sien, les cœurs achetés restent communs |

Une relecture indépendante de ces corrections y a trouvé six défauts, puis un septième, avant toute publication. Le plus
grave donnait jusqu'à quatre emblèmes en trop par Bête. Tous sont corrigés, sauf un, décrit dans les limites.

## Vu en jeu

| Essai | Résultat |
|---|---|
| Les deux coffres d'une chasse ouverts (drapeaux posés) | le jeu termine lui-même la chasse chez les deux |
| Fée et fin d'épreuve de l'hôte | restent à lui ; compteur de fées réparé de 0 à 1 ; faux « terminé » retiré |
| Une Bête chacun, puis un cœur acheté | 28 quarts chez les deux, le compte attendu |
| Cinq sanctuaires, deux cœurs achetés et une Bête chez l'hôte | l'invité a les deux cœurs et son réceptacle ; 0 emblème, le compte attendu |
| Jeu de l'invité tué 3 s après sa récompense, puis 3 s après celle de l'ami | chaque récompense revient une seule fois ; la tour faite entre-temps aussi |
| Sanctuaire caché sorti chez l'hôte | drapeau posé chez l'invité présent ; un second, sorti pendant son absence, arrive à son retour |

Tests automatiques : `test_seamless_ownflags`, `test_coop_share_idempotency`, `test_coop_orbcatch`, `test_coop_net`.

## Limites

- Tout le monde doit avoir la même version. Un joueur en bêta 10 à 12 placé tout près peut recevoir le sanctuaire avant la
  fin de sa propre scène.
- Le sanctuaire qui sort de terre n'a pas été filmé : seuls les drapeaux ont été contrôlés.
- Un sanctuaire terminé par l'ami pendant une absence reste à faire pour l'absent (il garde son emblème à gagner).
- Quêtes dont les pièces à déplacer sont réparties entre joueurs : pas jouées.
- `SAVAGEWIND_COOP_OWNFLAGS=0` et `SAVAGEWIND_COOP_RISE=0` retirent ces règles.
