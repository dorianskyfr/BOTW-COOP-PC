# Dialogues importants et règles du lanceur (2026-12-23)

Niveau : **E assisté**. Deux copies du jeu sur un seul PC, reliées par deux lanceurs. Ce n'est pas un essai entre deux maisons.

## Interventions de l'outil de pilotage
- Déplacements par `goto` et touches envoyées aux jeux. Sauvegardes d'essai importées comme nouvelles aventures.
- Lune de sang demandée par `coop bloodmoon`. Ennemis tués par `coop kill` pour regarder leur butin.
- Voix de Zelda : scène lancée par `coop event`, et drapeau `IsPlayed_Demo051_0` remis à 0 puis à 1 à la main. L'approche normale d'une créature divine a été vérifiée au sprint 8.
- Règles écrites dans le fichier de l'aventure, puis transmises par le lanceur comme en partie normale. Les interrupteurs de la page ont été vérifiés à part, sans le jeu.

## Dialogues importants
| Essai | Résultat |
|---|---|
| Vieil homme : invitation, refus, accord à distance, téléportation demandée, départ des deux côtés | réussi, dialogue joué jusqu'au bout |
| Impa : ami occupé avec Paya, puis disponible | réussi, grande scène synchronisée, étape de quête chez les deux |
| Dorefah : scène qui part toute seule en approchant | retenue, puis jouée jusqu'au bout ; `Water_Relic_Activated` à 1 et armure zora |
| Kaï | départ des deux côtés, `Wind_Relic_Activated` à 1 chez les deux |
| Riju | départ des deux côtés ; suite non jouée, la garde expulse les personnages sans tenue gerudo |
| Discussion ordinaire (Pru'ha avant l'heure) | non retenue, comme prévu |
| Ami déconnecté pendant l'attente (Impa) | l'hôte est prévenu, reparle, la scène part pour lui seul |

Pas essayé : Buldo (les personnages d'essai brûlent sans tenue), l'Arbre Mojo, la ligne du menu co-op, un accord retiré, trois joueurs et plus.

Limite : une fois le dialogue commencé, chacun lit et répond à son rythme.

## Règles
| Règle | Activée | Désactivée |
|---|---|---|
| Cinématiques et dialogues communs | attente et départ communs | l'hôte parle seul, l'ami n'est pas dérangé |
| Butin partagé (un seul exemplaire) | coffre : contenu chez celui qui ouvre ; objet ramassé : disparaît chez l'autre | chacun reçoit le contenu du coffre et garde son butin |
| Invitations aux combats | bannière reçue à distance (Ombre de foudre) | rien |
| Lune de sang commune | même scène au même moment | seulement chez l'hôte |
| Voix de Zelda | entendue par l'ami, 2 s après | seulement chez l'hôte |
| Dégâts entre joueurs | espadon de voyageur : 2 cœurs perdus ; os de Bokoblin : 5 quarts de cœur | coups donnés, aucun cœur perdu ; le jeu de l'ami lit bien la règle « désactivée » |

Défaut trouvé et corrigé : le jeu ne comptait que les armes placées exactement dans la main. Les armes à deux mains, placées sur l'avant-bras, et les bras de squelette ne touchaient jamais l'autre joueur.

## Fichiers publiés
- Le `savagewind.exe` du paquet est celui de la dernière série d'essais (même empreinte).
- Mise à jour du lanceur et du mod depuis la bêta 3, avec la vraie signature et un serveur local : réussie sur les deux installations d'essai, fichiers vérifiés.
- Avec ces fichiers : l'hôte parle à Impa pendant que l'ami discute avec une garde gerudo. L'hôte attend, l'ami accepte puis se téléporte, la scène démarre chez les deux.
- Lanceur : 64 combinaisons de règles relues sans écart. Page d'hébergement et salon vus avec un invité connecté. Défaut corrigé : le menu de gauche était vide à l'ouverture de la fenêtre.
