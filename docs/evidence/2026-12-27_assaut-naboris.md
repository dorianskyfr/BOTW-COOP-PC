# Assaut extérieur de Vah Naboris à deux — 27 décembre 2026

Deux jeux sur un seul PC, moteur 1.9.0, réseau local. Ce n'est pas un essai entre deux maisons.
Départ : point préparé `naboris-poste-de-guet` (casque remis à Riju). Placement près de Riju et heure du jour : outils de test.
Tout le reste est joué par les commandes de la manette, pilotées par un script : dialogue, morse, visée, flèches explosives.
Aucune vie de patte, aucun drapeau de victoire n'est posé par les outils pendant l'essai retenu.

## Avant

| Observation | Hôte | Invité |
|---|---|---|
| Dialogue de Riju, réponses, cinématique | ensemble | ensemble |
| Flèches explosives données par Riju | reçues | reçues |
| Morse et bouclier de Riju | le sien | le sien |
| Vie des quatre pattes après les tirs (sur 2) | 2, 1, 2, 1 | 1, 0, 0, 0 |

Chaque joueur menait donc son propre assaut, côte à côte. Les pattes éteintes par l'un restaient allumées chez l'autre.

## Correction (FEETSYNC)

- La vie de chaque patte est partagée. La plus basse compte pour tous. Le jeu éteint la patte lui-même et déclenche lui-même la fin.
- Chaque patte porte son numéro dans le jeu (avant gauche, avant droite, arrière gauche, arrière droite). Il est le même partout.
- Premier essai de la correction : une patte tout juste créée affiche 1 point de vie pendant un instant. C'était pris pour un coup, et les
  huit pattes perdaient la moitié de leur vie avant la première flèche. Une patte ne compte maintenant qu'après 2 secondes, et quand le
  compteur du jeu dit la même chose qu'elle.
- `SAVAGEWIND_COOP_FEETSYNC=0` : comme avant. Test : `tests/test_seamless_feet.c`.

## Après

| Moment | Hôte | Invité |
|---|---|---|
| L'hôte touche la patte 2 | éteinte | éteinte |
| L'invité touche la patte 3 | éteinte | éteinte |
| L'hôte touche la patte 0, puis la patte 1 | éteintes | éteintes |
| Fin de l'assaut (`Demo347_3`) | jouée | jouée en même temps |
| Entrée dans Naboris, paroles d'Urbosa | oui | oui |
| Étape de quête, interdictions de sauvegarder et de se téléporter levées | oui | oui |

Limites de cet essai :

- Les pattes ont commencé à 1 point de vie au lieu de 2, à cause du défaut décrit plus haut, corrigé ensuite. Le combat complet à 2 points
  de vie par patte n'a pas été rejoué. Les règles le sont par le test automatique.
- Plus d'une fois, les deux joueurs sont descendus de leur morse. Riju s'arrête alors et les protège, comme dans le jeu seul.
- Chaque jeu garde sa Naboris : jusqu'à 40 m d'écart ont été vus entre les deux, après une cinématique commencée plus tôt chez l'un.
- Mort d'un joueur, départ ou arrivée pendant l'assaut : règles testées automatiquement, non jouées.

## Invitation à un dialogue important

Vu au même endroit : l'invité laisse passer l'invitation (25 s). L'hôte reparle à Riju, rien ne s'affiche chez l'invité.
Maintenant l'invitation est montrée de nouveau, sauf si quelqu'un a déjà répondu. Vérifié à deux jeux. Test : `tests/test_coop_talk.c`.
