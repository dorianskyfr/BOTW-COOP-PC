# Longue partie à trois et coût du mod (27 décembre 2026)

Trois vrais jeux sur **un seul PC**, ligne lente simulée (60 ms par sens, 15 ms de variation, 1 % de pertes), sac commun. Les actions sont faites par des scripts. Ce n'est ni une vraie partie, ni un essai par internet.

## 41 minutes à trois

| | Résultat |
|---|---|
| Plantage, blocage, déconnexion | aucun |
| Mémoire de chaque jeu | 5,4 Go au départ, 6,5 Go après 8 min de voyages, 6,7 à 6,9 Go à la fin. La montée ralentit : environ 0,15 Go dans les 20 dernières minutes |
| Poignées et fils | stables (environ 1 750 et 100) |
| Images par seconde | 60 dans un jeu ; 38 à 60 dans les deux autres, le PC faisant tourner trois jeux |
| Morts et retours | 7 à 9 par jeu, sac commun rendu à chaque retour terminé |
| Sac à la fin | champignons et minerais égaux chez les trois ; pommes 302 chez deux joueurs. Le troisième était encore sur l'écran « Game Over » : son sac n'a pas pu être comparé |

Le point de départ de l'essai était à 50 m du sol : les joueurs morts retombaient de haut et remouraient. C'est un défaut de l'essai.

## Coût du mod par image

Profileur intégré, jeu de l'hôte, deux vrais jeux côte à côte au Relais des Géminés, deux captures de 12 s chacune.

| | ms par image |
|---|---|
| sans la correction (`SAVAGEWIND_COOP_FLAGIDX=0`) | 0,82 et 0,86 |
| avec | 0,37 et 0,47 (une troisième capture, 0,09, écartée : trop basse pour être crue) |

Chaque lecture d'un drapeau du jeu parcourait une liste de 42 000 entrées. Sa place est maintenant retenue et vérifiée à chaque lecture. L'objectif idéal de 0,3 ms n'est pas atteint. Avec trois jeux sur le même PC, la machine est saturée et la mesure ne vaut rien.
