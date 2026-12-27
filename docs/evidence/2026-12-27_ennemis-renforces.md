# Ennemis renforcés : leur mort vaut pour tous (27 décembre 2026)

Trois instances locales sur un PC (runs `s98` avant, `s99` après), version non publiée après la bêta 12, protocole 246. **Essais
assistés** : sauvegarde préparée, joueurs déplacés par commande, coup fatal envoyé par commande. La mort de l'hôte vient d'un vrai
tir de Gardien.

## Défaut

Au fil de l'aventure, le jeu remplace des ennemis par des plus forts : un Bobokoblin bleu là où la carte place un rouge. Il garde
pourtant leur mort sous le nom de la carte. Nous la cherchions sous le nom de l'ennemi affiché, qui n'existe pas. Sa mort n'était
donc annoncée à personne.

## Résultat

| Étape | Avant | Après |
|---|---|---|
| Ennemi de 72 PV tué à plusieurs | mort chez les trois | mort chez les trois, et annoncée |
| L'hôte meurt, son jeu recharge | l'ennemi revient à 72 PV chez l'hôte seul | il reste mort chez les trois |
| Lune de sang demandée par commande chez l'hôte | pas essayé | il revient à 72 PV chez les trois |

Pendant l'essai `s98`, vie de l'ennemi égale chez les trois joueurs à chaque lecture. Le jeu du troisième joueur a aussi été fermé
de force : les deux autres ont continué normalement.

Test automatique : `tests/test_seamless_mapname.c`.

## Limites

- Un seul type d'ennemi essayé.
- Un partenaire resté sur une version plus ancienne n'annonce toujours pas ces morts.
