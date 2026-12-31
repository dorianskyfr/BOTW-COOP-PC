# ROADMAP — BOTW Seamless Coop natif

Objectif prioritaire : toute l'aventure principale jouable en coop seamless avant Noël 2026, si c'est techniquement réalisable.
Objectif final : BOTW complet, DLC et mode Expert compris, jusqu'à 8 joueurs.

L'état réel de chaque point se trouve dans [docs/MATRICE_VALIDATION.md](docs/MATRICE_VALIDATION.md). Ici figurent l'ordre et les priorités. Les « G » renvoient aux manques de [MIGRATION_AUDIT.md](MIGRATION_AUDIT.md).

## Point du 31 décembre

La [RC 4.4](docs/evidence/2026-12-31_rc4.4.md) ferme l'audit du code. Avant la 1.0, il reste surtout ce qu'un seul PC ne peut pas montrer : [une partie de plusieurs heures entre deux maisons](docs/PROTOCOLE_DEUX_FOYERS.md), reprise le lendemain, avec les journaux des deux joueurs. Ensuite : cause des `Enemy_*_Dark` attachés et relâchés sans fin, passage au moteur Savage Wind 0.7.3, cadeaux entre joueurs.

## Riju à distance

[Essai à 1 692 m réussi](docs/evidence/2026-12-21_riju-distance.md), y compris le retour à une ancienne sauvegarde. Restent l’ouverture du coffre en direct sur PC et la coupure de connexion pendant la remise.

## Remise à Riju

La [remise sur PC](docs/evidence/2026-12-21_riju-catalogue.md) est démontrée à proximité. Pour G6, vérifier les bonus des équipements avant toute mutation.

## Point du 21 décembre

Les essais de rattrapage à l’intérieur des Créatures et l’entrée conjointe dans la salle de Ganon sont documentés dans [le relevé du sprint 3](docs/evidence/2026-12-21_sprint3.md). Restent les combats, les libérations en direct, les quatre pouvoirs et la fin étoilée. Pour G6, lier durablement le profil distant avant le premier débit et vérifier le catalogue et les opérations natives sur copies.

## Point du 22 décembre

Invitations aux combats, Lunes de sang communes et voix de Zelda à distance : niveau E en local ([invitations](docs/evidence/2026-12-21_invitations-combats.md), [Lunes et voix](docs/evidence/2026-12-22_lune-de-sang-et-voix-de-zelda.md)). Reste en P0 : Naboris et l'Ombre de foudre.

Ganon et la fin (G5) : niveau E assisté à deux ([relevé](docs/evidence/2026-12-22_ganon-epilogue-pc.md)). Restent le joueur éloigné et connecté au dernier coup, les Fléaux du château et la baisse initiale des PV.

Rudania : combat, libération et Bouclier de Daruk au niveau E ([relevé](docs/evidence/2026-12-22_ombre-feu-pc.md)). Reste le bouclier de feu après un rechargement en phase 2.

Lanceur Windows : niveau E sur un PC ([relevé](docs/evidence/2026-12-22_lanceur-windows.md)). Restent un second PC, Windows 10, le LAN et internet.

## P0 — Avant Noël
| # | Chantier | État au 20/12 |
|---|---|---|
| 1 | Base Savage Wind validée en local (avatars, combat, PV, ennemis, objets, runes, heure, météo, réanimation, reconnexion, écran partagé, réseau) | Connexion 2 et 3 instances : niveau E. Le reste est à faire. |
| 2 | Progression collective (G1–G3) : journal, rattrapage, étapes, objets de quête | Livré. Niveau E sur l'exemple du casque |
| 3 | Chaînes d'étapes pour toute l'histoire : Plateau, Cocorico, Elimith, 4 créatures, château | 3 chaînes ; générateur `gen_steps.py` prêt. Les libérations et les retours aux villages passent déjà par FARQUEST et G4 |
| 4 | Victoire collective et fin du jeu (G4, G5) : réceptacles, pouvoirs de Prodige, GameClear, générique, sauvegardes étoilées | G4 : niveau E (Rudania, 3 joueurs). G5 : niveau E assisté, 2 joueurs |
| 5 | Identité persistante (G7) et échanges durables (G6) | G7 : niveau E. G6 : niveau E à deux joueurs, menu compris, désactivé par défaut ([relevé](docs/evidence/2026-12-22_g6-dons.md)). Restent trois joueurs et plus, Expert, et l'objet donné avant toute sauvegarde |

## P1
- Monde partagé : extension de ONEWORLD, avec butin individuel ou collectif au choix.
- Mode Expert et DLC : d'abord en solo natif, puis en coop, avec refus des sessions de mode incompatible.
- Jusqu'à 8 joueurs : clients simulés (`test_coop_net multi*`), puis instances réelles à mémoire réduite.
- Chat textuel (G10).
- Dialogues, cinématiques et sons (G9, G14).
- Réseau : fiabilité des événements relayés (G15), mot de passe (G11), migration d'hôte (G12), relais facultatif contre le CGNAT.

## P2
- Performances : coût par joueur, mémoire par instance (environ 6,5 Go aujourd'hui), mesures image par image (1 % low).
- Installeur et canal de mise à jour propre au fork.
- RC privée. Pas de release sans l'accord de Dorian.
