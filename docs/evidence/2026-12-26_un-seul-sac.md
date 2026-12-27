# 2026-12-26 — Inventaire et rubis partagés : un seul sac, une seule fois

Suite de [coffres et duplications](2026-12-26_coffres-et-duplications.md). Travail fait après la bêta 12, pas encore publié. Protocole 246 inchangé : une version plus ancienne ignore les nouveaux messages et se comporte comme avant.

- **jeu** : vrais jeux sur un seul PC, points préparés, objets ajoutés et téléportations par les outils de test. Ce n'est ni une partie naturelle, ni un essai entre deux maisons.
- **simulé** : `tests/test_seamless_onepouch.c` fait tourner le vrai fichier du mod pour 2 à 4 joueurs, avec un modèle du sac et du réseau.
- **test** : `tests/test_coop_share_idempotency.c`, le vrai code des partages avec un faux jeu autour.

## Corrigé

| Problème de la bêta 12 | Effet | Vérifié |
|---|---|---|
| Rubis partagés, coffre de rubis ouvert par deux joueurs ensemble | Payé deux fois | test ; jeu |
| Plus de 256 récompenses en attente | Les suivantes perdues | test (1 000 partages, 300 récompenses) |
| Inventaire partagé, sauvegarde choisie dans le menu | Tout le groupe perdait ce qu'il avait trouvé depuis, et retrouvait ce qu'il avait dépensé | simulé ; jeu, défaut vu avant correction |
| Inventaire partagé, jeu planté puis relancé sur une vieille sauvegarde | Objets vendus ou mangés revenus pour tous, coffres de la session à rouvrir | simulé ; jeu |
| Mort sans personne d'autre en ligne | La différence avec la sauvegarde partait au groupe comme des pertes | simulé |

Règle : chaque joueur dit d'abord qui il est et quel sac il a. Le numéro du sac reste le même après une simple coupure de connexion, et change quand une sauvegarde l'a remplacé. Un joueur connu qui revient avec un autre sac reçoit celui du groupe, et ses anciennes quantités ne comptent pas. Une première rencontre réunit les sacs comme avant, et aussi le retour d'un joueur absent plus de 10 minutes ou qui a joué seul plus de 3 minutes : ses trouvailles comptent. `SAVAGEWIND_COOP_ONEPOUCH=0` revient au comportement précédent.

## En jeu

| Essai | Résultat |
|---|---|
| Deux joueurs ouvrent le même coffre de 100 rubis à 22 ms d'écart, rubis partagés | 100 → 200 pour les deux, payé une fois |
| Même coffre sans partage | 100 rubis chacun |
| Coffre à petite clé ouvert ensemble, inventaire partagé | Une clé chacun |
| L'invité, puis l'hôte, charge une ancienne sauvegarde par le menu | Sac du groupe inchangé chez les deux |
| Achat unique posé par l'outil de test avant ce chargement | Toujours acquis |
| Jeu de l'invité tué, toutes ses sauvegardes remises à une version plus ancienne | Sac du groupe rendu, coffre resté ouvert, rien ne change chez l'hôte |
| Trois jeux, celui de l'hôte tué et relancé sur une ancienne sauvegarde | Même sac chez les trois |
| Jeu de l'invité figé 70 s pendant que l'hôte joue et meurt | Même sac chez les deux à la fin |
| Invité planté, un joueur **nouveau** arrive pendant son absence, l'invité revient sur une vieille sauvegarde (27 décembre) | Même sac chez les trois, rien de rendu ni de compté deux fois |
| Sans partage : jeu de l'invité tué juste après un coffre | Coffre fermé et rubis absents ensemble ; rouvert, 100 rubis chez l'invité, rien de plus chez l'hôte |

Le simulateur échoue quand la correction est coupée. Il couvre aussi une liste reçue incomplète, une place reprise par un autre joueur et le partage coupé puis remis.

## Revues

Une revue indépendante a relu ce travail deux fois. La première version était fausse à trois joueurs et pour les rubis et les plats : elle a été réécrite. La deuxième a trouvé deux défauts sérieux, corrigés, et ces cas sont dans le simulateur. Un défaut de cette dernière correction n'a été vu qu'en jeu ; il est corrigé et ajouté au simulateur.

Troisième lecture (27 décembre) : deux duplications reproductibles à trois joueurs, corrigées. Un joueur arrivé pendant l'absence d'un autre ne savait pas que celui-ci revenait d'une vieille sauvegarde ; et un joueur qui perdait la connexion avant d'avoir reçu tout le sac n'était plus reconnu comme en retard. Celui qui sait prévient maintenant les autres, et le joueur qui revient attend leur réponse (8 secondes au plus) avant de parler de ses objets. Sans ces règles, le simulateur échoue. Reste connu : à trois, un changement fait pendant l'aller-retour de la liste peut manquer chez le joueur revenu.

## Pas couvert

- Un joueur revenu dont les amis restent en menu compte comme membre du groupe après 10 secondes, avant d'avoir reçu le sac.

- Quatre vrais jeux et plus, avec ce réglage ; plats mangés entre les deux ; bonus d'armes différents.
- Un achat fait après la dernière sauvegarde par le joueur dont le jeu plante : l'achat est perdu, les rubis du groupe restent dépensés.
- Deux ramassages dans la même fraction de seconde que le retour d'un joueur : l'écart se corrige au prochain échange des sacs.
