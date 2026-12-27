# Mode Expert : une seule réserve de vie par ennemi (27 décembre 2026)

Deux instances locales sur un PC (runs `s92` à `s95`), version non publiée après la bêta 12, protocole 246. **Essais assistés** :
joueurs posés près de l'ennemi, vie rendue par l'outil. Une partie des coups est envoyée par commande.

## Comment le jeu fait

En Expert, un ennemi blessé ne regagne pas sa vie directement. Il remplit une réserve à part, que les coups vident avant de
toucher la vie. Un coup arrête le remplissage un moment. Lu dans le code du jeu, puis relu en mémoire pendant les essais.

## Défaut

Chaque jeu tenait sa propre réserve. Au même moment, elle valait 3 chez l'hôte et 22 chez l'invité : un ennemi usé par un
joueur était encore protégé chez l'autre.

## Correction

Le jeu qui fait bouger l'ennemi donne sa réserve aux autres, à chaque changement puis chaque seconde. Les coups des autres joueurs
la vident aussi. Une première idée (« la régénération est annulée en coopération ») était fausse : essayée, puis retirée avant
tout envoi.

## Vu en jeu, Bobokoblin de 240 PV

| Essai | Résultat |
|---|---|
| L'invité frappe | réserve de 60 à 0 chez les deux |
| Personne ne frappe | elle se remplit chez les deux ensemble |
| Coups alternés, l'ennemi change de jeu | vie et réserve égales à chaque lecture (vie 180 puis 176) |
| L'invité tue | mort chez les deux au même coup |

Test automatique : `tests/test_seamless_pool.c`. Relecture indépendante faite, remarques corrigées.

## Limites

- Un seul type d'ennemi. Boss, ennemis dorés, trois joueurs et plus, longue partie Expert : pas essayés.
- Un coup donné à l'instant précis où l'ennemi change de jeu peut ne pas vider la réserve.
- Un partenaire resté sur une version plus ancienne garde sa propre réserve.
