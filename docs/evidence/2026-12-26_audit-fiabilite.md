# Audit de fiabilité : réseau, journal, récompenses (2026-12-26)

Chaque point a d'abord été retrouvé dans le code. Les mesures « réseau » sont des **simulations sur un seul PC** : de vraies copies
du module réseau, une par processus, avec latence et pertes ajoutées. Ce ne sont pas des essais entre deux maisons.

## 1. Événements perdus quand une file réseau est pleine

Avant : 128 places par joueur et 8 événements en route à la fois. À partir de trois joueurs, un événement que l'hôte faisait
suivre à un invité dont la file était pleine disparaissait, alors que son auteur avait reçu l'accusé de réception.

`tests/test_coop_netload.c`, même programme avant et après :

| Scénario | Avant | Après |
| --- | --- | --- |
| 2 joueurs, 60 ms ± 20, 10 % de pertes, 600 événements chacun | envoi refusé 940 fois, pas fini en 20 s, délai médian 2,8 s | tout arrive en 5,5 s, délai médian 0,4 à 0,8 s |
| 4 joueurs, 5 % de pertes, un joueur figé 6 s, 400 chacun | 52 à 876 événements manquants par joueur | aucun manquant |
| 8 joueurs, 40 ms, 3 % de pertes, 150 chacun | 780 à 838 manquants sur 1 050 chez chaque invité | aucun manquant, délai médian 0,2 à 0,35 s |

Aucun doublon ni désordre dans les deux cas. Les effets de passage (flammes, rayons…) peuvent encore être refusés quand un joueur
est en retard : ils ne prennent plus la place du reste.

## 2. Journal de progression

- Une ligne coupée par une panne se collait à la suivante : deux étapes perdues. Chaque ligne porte maintenant une somme de
  contrôle, et un fichier abîmé est réparé après copie (`journal.tsv.damaged`).
- Une écriture refusée (disque plein, fichier tenu par un autre programme) était oubliée. Elle est reprise jusqu'à réussir.
- L'identifiant du joueur et celui de la partie étaient réécrits sur place : une panne pouvait les vider, et le joueur devenait un
  inconnu. Ils sont remplacés d'un seul coup, et jamais écrasés quand le fichier est seulement illisible sur le moment.
- `tests/test_seamless_store.c` : la dernière ligne est coupée à chaque octet possible ; un programme est tué douze fois pendant
  qu'il écrit. Aucune étape annoncée comme écrite ne manque.

## 3. Récompenses

- Une arrivée en pleine scène perdait les étapes au-delà de la 1 024e (une longue partie en a environ 2 500).
- La même étape envoyée par deux joueurs additionnait ses objets : récompense en double à partir de trois joueurs.
- Une étape dont les objets tardaient plus d'une seconde était appliquée sans eux.
- Après le chargement d'une ancienne sauvegarde, les étapes revenaient sans leur récompense.
- Un objet unique noté sur deux étapes était donné deux fois.

Essai en jeu (s24-journal, deux instances sur un PC) : sauvegarde plus ancienne que son journal, journal **préparé** avec une ligne
coupée et la tenue zora notée sur deux étapes. Chez l'hôte : fichier réparé, 7 étapes remises, une seule tenue. Chez l'invité : 7 étapes
rattrapées, une seule tenue.

## 4. Partages mélangés de trois joueurs et plus

Essai : deux vrais jeux sur un PC et **deux joueurs simulés** (`tools/seamless/pilot/sim_player.c` : le vrai code réseau, sans jeu)
qui envoient des drapeaux et des objets choisis, entremêlés exprès. Deux des trois coffres portent un nom inventé.

| Cas | Avant | Après (s25c-melange, hôte et invité) |
| --- | --- | --- |
| Coffre de A, quête de B, puis l'arme de A | la nature du partage n'était pas gardée par joueur | l'arme reste à A |
| Quête de B, coffre de A, puis la récompense de B | même défaut : récompense prise pour un butin | 7 fruits reçus une fois |
| Quête de A, puis un coffre de A | l'arme du coffre notée comme récompense de la quête | journal : la quête et ses 3 fruits seulement |
| Quête reçue quand la sauvegarde est interdite | drapeau en attente, récompense jetée (vu dans s25-melange) | l'étape attend avec ses objets, puis les donne |
| Quête reçue juste après un chargement | pas notée au journal (vu dans s25b-melange) | notée avec ses objets |

## 5. Objet ramassé à deux, plat donné à un joueur qui part

Même montage avec un joueur simulé (s25d-course, s25e-plat).

- Un invité ramasse un fruit, le joueur simulé dit l'avoir pris au même moment : l'invité garde le sien. Avant, d'après le code, les
  deux invités rendaient le leur, chacun pensant que l'hôte l'avait.
- L'hôte donne un plat au joueur simulé, qui part sans répondre. Avant : plat retiré et jamais rendu (vu : absent après 45 s). Après :
  il revient dans le sac au bout de 30 s.

## 6. Arrêts brutaux pendant le rattrapage (s26-coupures)

Deux vrais jeux sur un PC, journal **préparé** de 44 étapes chez l'hôte, dont 27 absentes de la sauvegarde avec un fruit chacune. Le
jeu de l'invité est tué net (`TerminateProcess`) trois fois, chaque fois après 8 étapes appliquées, puis relancé avec sa sauvegarde
d'avant. À la fin : 26 étapes et 26 fruits, aucun en trop. La 27e, `Boko_Away`, n'est pas une étape partageable : elle est refusée.

## 7. Trafic, processeur, attente

| Mesure | Avant | Après |
| --- | --- | --- |
| Vrai jeu, 2 joueurs sur un PC, chaque sens (s27-zip0 / s27-zip1) | 81 Ko/s | 17 Ko/s |
| 8 joueurs simulés, envoi de l'hôte (états simplifiés, presque vides) | 1 199 Ko/s | 121 Ko/s |
| 8 joueurs simulés, attente du jeu par image chez l'hôte | 55 µs | 3 µs |

Les zéros des paquets sont compactés (`runtime/coop/seamless_zip.h`), seulement vers un jeu qui a dit savoir les lire. Essayé dans les deux
sens avec l'ancien code réseau : tout arrive. 
**Vrai hôte avec huit joueurs** (s28-huit) : deux vrais jeux et six joueurs simulés qui tournent autour de l'hôte. Avec les paquets d'avant
pour les six simulés, l'hôte envoie 1 494 Ko/s ; avec les nouveaux, 246 Ko/s. Dans les deux cas 60 images/s, et la mémoire du jeu reste
stable (5 553 puis 5 539 Mo en neuf minutes). Huit vrais jeux n'ont jamais été réunis.
