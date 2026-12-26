# 2026-12-26 — Fiabilité vers la 1.0

Travail fait après la bêta 9. Les récompenses incomplètes et les écritures reprises sont dans la bêta 10 ; le reste est dans la bêta 11. Protocole 246 inchangé. Tout a tourné sur un seul PC.

Trois sortes d'essais, à ne pas confondre :

- **jeu** : de vrais jeux, pilotés par des outils, depuis des points préparés ;
- **simulé** : le vrai code réseau, sans le jeu ;
- **test** : un programme de `tests/`, avec des données inventées.

Aucun de ces essais n'est une partie naturelle ni un essai entre deux maisons.

## Corrigé

| Problème | Effet avant | Vérification |
|---|---|---|
| Récompense incomplète après 60 s | étape validée, récompense perdue | test ; jeu : jamais validée après 70 s, copie entière d'un autre joueur prise une fois |
| Écriture refusée par le disque | ligne du journal perdue | test ; jeu : journal tenu par un autre programme, réécrit ensuite |
| Place d'un invité rendue par l'hôte | invité ignoré jusqu'à la fermeture de son jeu | test ; jeu : invité figé, remplacé, revenu seul |
| Invité d'une version plus ancienne très en retard | aurait été exclu par la correction précédente | test : il garde sa place, comme avant |
| Copie d'une étape sans sa récompense arrivée en premier | récompense perdue | test ; jeu : 2 vrais jeux et 2 joueurs simulés, la copie entière est prise chez les deux |
| Étape déjà faite, récompense absente du journal | un joueur arrivé plus tard ne l'aurait pas reçue | jeu : récompense notée dans les deux journaux |
| En Expert, à trois ou plus | un invité refusait les étapes d'un autre invité | relecture du code ; **pas rejoué en Expert à trois** |
| Salle mélangée, Normal et Expert | un invité ne connaissait pas toujours le mode des autres | jeu : 2 vrais jeux en Normal, 1 joueur simulé en Expert ; ses étapes sont refusées, celles du joueur Normal prises entières |
| Plat donné pendant une reconnexion | plat dans les deux sacs | test ; jeu : dons normaux et croisés seulement, **pas la reconnexion** |
| Même objet ramassé par trois joueurs | deux pouvaient le garder | test de la règle ; **pas rejoué en jeu** |
| Journal illisible au chargement | pouvait être pris pour celui d'une autre partie | relecture du code |

La règle « une étape n'est prise que d'un joueur identifié » a bloqué un moment les étapes entre invités. Une relecture indépendante l'a vu avant toute publication. Une seconde relecture a trouvé cinq autres cas ; quatre sont corrigés, le cinquième est le premier point de « Reste ».

## Réseau et endurance (simulé)

- Huit joueurs, 25 minutes, 5 % de pertes, 12 coupures de 5 s chacun : 18 000 événements par joueur, 0 manquant, 0 faux. Mémoire de 27,4 à 25,9 Mo, poignées stables.
- Huit joueurs, 80 ± 80 ms, 10 % de pertes, paquets doublés et en désordre, coupures répétées : rien de perdu.
- Une attente de 64,7 ms de l'hôte a été vue une fois, PC chargé. Elle n'est pas expliquée.

## Arrêts brutaux (jeu)

Invité arrêté de force sept fois pendant une sauvegarde manuelle : chaque fichier entier, retour en jeu à chaque fois. Le jeu écrit ses sauvegardes sur place : une coupure de courant au milieu d'une écriture n'est pas couverte.

## Vitesse (jeu et joueurs simulés)

Part du mod dans le fil principal, 7 partenaires, simulés pour la plupart :

| | ms par image |
|---|---|
| avant | 2,28 |
| fichiers des tenues retenus | 1,11 |
| sol sous les pieds retenu aussi | 0,76 (un seul jeu ouvert : pas exactement la même mesure) |

Un hôte et six joueurs simulés : 60,05 images par seconde, 99 % des images sous 17,1 ms, la plus longue 21,4 ms.

## Reste

- Un joueur part au milieu d'une récompense, et un autre connaît la même étape sans cette récompense : l'étape attend le retour du premier, ou la session suivante. C'est voulu : elle n'est pas validée incomplète.
- Un plantage dans les 40 secondes qui suivent une récompense peut laisser l'étape hors du journal.
- Dans une salle pleine, un joueur coupé peut attendre 30 s avant de revenir.
- Huit vrais jeux, et deux maisons : jamais essayés.
- Au château, l'Ombre de foudre n'est pas vaincue par le pilotage : ses dégâts restent à 0, cause inconnue.
