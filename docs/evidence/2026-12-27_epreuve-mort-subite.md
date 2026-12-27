# L'épreuve de la Tétralame Mort-Subite à deux — 27 décembre 2026

Deux jeux sur un seul PC, moteur 1.9.0, réseau local. Ce n'est pas un essai entre deux maisons.

Interventions des outils : le début de la quête « L'Ode aux Prodiges » (acceptée, épée visible sur l'autel) est posé par commande, les
joueurs sont placés près de l'autel puis hors du plateau, et la fin de l'épreuve (`BalladOfHeroes_Step03`) est posée par commande chez
l'hôte. Prendre l'épée et abandonner l'épreuve sont joués par le jeu. **Les quatre camps et le parcours des quatre sanctuaires n'ont pas été joués.**

## Quatre défauts trouvés

| Défaut vu en jeu | Cause | Correction |
|---|---|---|
| Dès qu'un joueur commence, l'autre, ailleurs en Hyrule, subit en boucle la scène « tu as quitté l'épreuve » (30 s) | l'étape de l'épreuve (`Step02`) était partagée | elle reste propre à chacun ; une partie déjà touchée est réparée |
| Prendre l'épée est impossible si le partenaire est loin | c'était un « dialogue important », qui attend tout le monde | l'autel n'attend plus personne |
| Le joueur voisin reçoit une deuxième épée | la scène de l'épée était rejouée chez lui | cette scène et celles de l'abandon et de la fin sont propres à chacun |
| L'épée n'est pas sur l'autel chez le partenaire | seul le jeu qui a vu la scène d'introduction la montre | elle y apparaît aussi |

## Après

| Moment | Hôte | Invité |
|---|---|---|
| L'hôte prend l'épée, l'invité est à 2,2 km | un quart de cœur, épée en main | rien ne change, l'épée l'attend sur l'autel |
| L'invité vient prendre la sienne | garde la sienne, pas de doublon | un quart de cœur, épée en main |
| L'hôte quitte le plateau | scène d'abandon, cœurs rendus, épée reprise | son épreuve continue |
| La fin est obtenue par l'hôte (posée par commande) | étape suivante | attend : il tient encore l'épée |
| L'invité quitte le plateau | | scène d'abandon, puis l'étape suivante arrive, plus d'épée sur l'autel |

### La fin, dans le dernier sanctuaire

Points préparés : les deux joueurs démarrent dans ce sanctuaire, les trois autres sont posés comme terminés, l'épée est mise dans le sac au
chargement. Le moine, ses scènes et la fin de l'épreuve sont joués par le jeu.

| Joueurs | Résultat chez les deux |
|---|---|
| Les deux avec l'épée, un quart de cœur | même scène ensemble, cœurs rendus, épée brisée et retirée, étape suivante, les quatre chants ouverts |
| Les deux sans l'épée (celui qui accompagne) | même fin, aucune épée gardée |

Restent communs : les camps vaincus, les sanctuaires sortis de terre, la fin de l'épreuve. L'épée prêtée n'entre jamais dans le sac
partagé, les échanges ni la restitution du sac après une mort.

Relecture indépendante : un cas de plus corrigé, recharger une sauvegarde prise en pleine épreuve après l'avoir gagnée. Il n'a pas été
rejoué en jeu.

`SAVAGEWIND_COOP_ONEHIT=0` : comme avant. Tests : `tests/test_seamless_onehit.c`.
