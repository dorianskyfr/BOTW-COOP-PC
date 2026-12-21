# Outils de pilotage assisté (tests en jeu)

Ces outils pilotent une instance lancée par `run_multi.ps1` à travers son port de contrôle (`-ControlBase`). Ils
n'écrivent jamais les PV, les drapeaux ni les récompenses. Chaque utilisation doit figurer dans la preuve de l'essai.

- `ctl.py PORT commande` ou `ctl.py PORT --seq "cmd / wait 1 / cmd"` : client du port de contrôle.
- `blight_bow.py PORT LOG SECONDES [hauteur] [x y z]` : tir à l'arc sur un Fléau depuis une plateforme.
  - Il vise la position réelle du boss, lue dans le journal (`coop enemies`).
  - Il attend la fin des attaques et vérifie que chaque flèche quitte le pouch.
  - Il ramène Link sur la plateforme s'il tombe.
  - Le nom du boss est réglé pour l'Ombre d'eau (`Enemy_SiteBoss_Spear`). Il faut l'adapter pour les autres Fléaux.
- `save_flags.py SAVE...` : lit quelques valeurs d'un `game_data.sav`, en lecture seule.

Recette de l'Ombre d'eau (phase 2) :
1. Monter sur la plateforme (13,35 ; 6,08 ; −28,35).
2. Lancer `blight_bow.py PORT LOG 120 8`.
3. Prévoir au moins 4 cœurs : à 1 cœur, Link est interrompu en permanence.

Commandes à ne jamais utiliser dans un essai : `life N` (écrit les cœurs) et toute commande de drapeau.
