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

## Aventure neuve, par le lanceur

Hôte et invité lancés par deux lanceurs d'essai (création, code de partie, connexion directe) sur le même PC.

Premier essai : l'aventure Expert commençait en **Normal**, sans avertissement. Sans aucune sauvegarde, le jeu n'a pas d'écran
titre et passe directement à une nouvelle partie. Corrigé dans `runtime/coop/seamless_newgame.inc`.

| Étape, après correction | Résultat |
| --- | --- |
| Aventure créée en Expert, premier lancement | les deux joueurs en Expert : emblème, journal `seamless/expert`, Chuchus de glace moyens au lieu de petits |
| Jeux fermés normalement, partie relancée | écran titre « Mode expert », sauvegardes Expert, « Continuer » : les deux joueurs reprennent en Expert |
| Aventure créée en Normal (témoin) | les deux joueurs en Normal, petits Chuchus |

![Première partie d'une aventure Expert, hôte et invité](2026-12-26_expert-premiere-partie.jpg)

Régénération des ennemis : voir le [relevé du 27 décembre](2026-12-27_reserve-expert.md).

Pas encore essayé : ennemis dorés, boss en Expert, longue partie Expert, joueur sans DLC (le lanceur doit refuser de lancer le jeu ; écrit, jamais essayé).
