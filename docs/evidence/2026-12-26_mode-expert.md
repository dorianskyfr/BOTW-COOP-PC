# Mode Expert choisi avec l'aventure (2026-12-26)

Niveau de preuve : E, deux instances sur un seul PC, manette pilotée, version fusionnée (protocole 246). Ce n'est ni une partie
naturelle ni un essai entre deux maisons.

Les deux jeux sont lancés avec `SAVAGEWIND_COOP_DIFFICULTY=expert`, la variable que le lanceur donne à l'hôte et aux invités.

| Étape | Résultat |
| --- | --- |
| « Continuer » dans le menu du mode normal | le jeu pose sa propre question « Voulez-vous jouer en mode expert ? » |
| « Annuler » | retour au menu, rien n'est lancé |
| « OK » | menu du mode Expert chez les deux joueurs |
| « Jouer en mode normal » | refusé, message « Cette aventure est en mode Expert. » |
| « Nouvelle partie » chez les deux | réveil de Link, emblème du mode Expert, journal rangé dans `seamless/expert` |
| Cinq endroits du Plateau, les deux joueurs côte à côte (déplacement par commande de développement) | mêmes ennemis chez les deux : Bobokoblins bleus (72 PV), Chuchus renforcés, plateformes volantes |

![Écran titre, refus du retour en normal et nouvelle partie à deux](2026-12-26_expert-titre.jpg)

Pas encore essayé : régénération des ennemis partagée, ennemis dorés, boss en Expert, sauvegarde et reprise d'une aventure Expert
par le lanceur, joueur sans DLC (le lanceur doit refuser de lancer le jeu ; écrit, jamais essayé).
