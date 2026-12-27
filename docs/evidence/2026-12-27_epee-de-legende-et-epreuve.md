# Épée de légende et Épreuve de l'épée (27 décembre 2026)

Deux instances locales sur un PC (runs `s87` à `s91`, puis `s96`), version non publiée après la bêta 12, protocole 246. **Essais assistés** :
sauvegarde préparée avec 13 cœurs, drapeaux de l'épreuve posés au lancement, ennemis vaincus par commande, joueurs posés
devant les sorties, vie rendue par l'outil. Les combats eux-mêmes n'ont donc pas été gagnés à l'épée.

## Règle

Chaque joueur retire **sa propre** Épée de légende du socle, avec **ses** 13 cœurs. Chacun a aussi sa propre Épreuve de
l'épée : son étage, son sac mis de côté, son bonus de puissance. Quand deux joueurs sont au même étage, ils se voient et
partagent les ennemis.

## Défauts trouvés et corrigés

| Défaut | Effet | Correction |
|---|---|---|
| Un joueur à moins de 50 m quand l'autre retire l'épée | il recevait l'épée sans la retirer | l'épée, son drapeau et sa scène restent propres à chacun |
| Même cas, en coopération à un seul monde | l'épée pouvait manquer sur son socle | elle y est remise si le joueur ne l'a jamais eue |
| Scène de l'épée rejouée chez le voisin, même s'il avait déjà la sienne | joueur bloqué pendant la scène | plus de scène imposée |
| Descente d'étage rejouée chez le partenaire | un joueur entraîné trop tôt, ou laissé derrière | chacun descend quand il veut |

Une relecture indépendante a trouvé un chemin de plus par lequel l'épée pouvait arriver en cadeau : fermé, avec un test.

## Vu en jeu

| Essai | Résultat |
|---|---|
| L'hôte retire l'épée, l'invité à côté | l'invité reste libre et n'a pas l'épée |
| L'invité retire ensuite la sienne | une épée chacun |
| Entrée dans l'épreuve l'un après l'autre | sac mis de côté chez chacun, même premier étage |
| Descentes séparées | chacun à son étage, retrouvailles à l'étage suivant |
| Première partie en entier (12 étages et la salle de l'épée) | les deux finissent ; +10 de puissance chacun, sac rendu |
| Deuxième partie en entier (16 étages et la salle de l'épée) | les deux finissent ; puissance à +20 chacun, sauvegarde de nouveau permise |
| Troisième partie, premier étage : l'hôte meurt pour de vrai | il revient devant le socle et peut la relancer ; l'invité reste dans son épreuve |
| Vraies morts dans l'épreuve (Moblin ; Gardien fixe, partie 2) | Game Over, retour devant le socle avec son sac, puissance et partie gagnée gardées |

Tests automatiques : `tests/test_seamless_swordscene.c`, `tests/test_seamless_ownflags.c`, `tests/test_coop_share_idempotency.c`.

## Limites

- Partie 3 (23 étages) : commencée à deux, pas finie. Nos commandes ne détruisent pas les squelettes de son premier étage ; à
  l'épée, ils se détruisent.
- Un partenaire resté sur une version plus ancienne peut encore envoyer sa scène.
- Trois joueurs et plus : pas essayé.
