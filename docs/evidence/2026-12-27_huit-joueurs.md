# Une partie à huit : trois vrais jeux et cinq joueurs simulés (27 décembre 2026)

Run `s99`, un seul PC, version non publiée après la bêta 12, protocole 246. **Simulé en partie** : les cinq joueurs ajoutés
utilisent le vrai code réseau du mod, sans le jeu (`tools/seamless/pilot/sim_player.c`). Ce n'est pas un essai à huit vrais jeux.

| Mesure | Trois jeux | Avec cinq joueurs simulés, 60 s |
|---|---|---|
| Hôte, images par seconde (médiane, minimum) | 57,4 ; 49,2 | 54,4 ; 49,3 |
| Invité 1 | 60 ; 60 | 60 ; 60 |
| Invité 2 | 58,2 ; 51,2 | 54,6 ; 49,6 |

- Les huit places sont occupées. Aucun paquet perdu par le relais.
- Cinq joueurs sans le bon code de partie n'ont pas été admis, sans effet sur la partie.
- Après le départ des cinq, les trois jeux continuent.

Les trois jeux se partagent la même carte graphique : ces chiffres ne disent pas ce qu'un PC par joueur donnera. Combats, quêtes
et inventaire à huit : pas essayés. Réseau local au PC, sans délai ni perte.
