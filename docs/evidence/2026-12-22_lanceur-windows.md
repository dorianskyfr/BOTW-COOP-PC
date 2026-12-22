# Lanceur Windows : essais du 22 décembre 2026

Un seul PC (Windows 11, RTX 3070). Version `0.9.0-beta.1`, copie portable dans un dossier avec espace et accent, vrai
Savage Wind 1.9.0. Actions lancées par `--cli`, qui appelle le même moteur que les boutons.

| Essai | Résultat |
|---|---|
| Tests automatiques | 79/79 |
| Fenêtre réelle, 4 pages (`--selftest`) | affichées : [accueil](lanceur-accueil.png), [maintenance](lanceur-maintenance.png) |
| Installation puis préparation depuis les fichiers du joueur | réussies, préparation 38 s |
| Lancement du jeu, rôle hôte | jeu ouvert, port 47010, code actif |
| Sonde vers ce jeu | réponse en 5 ms, 1/2 joueurs, protocole 243 |
| Second lancement ou installation, jeu ouvert | refusés |
| Lancement du jeu, rôle invité | connecté à l'hôte : joueur 1, sonde 2/8 |
| Mise à jour vers une beta.2 d'essai signée, serveur local | mod et lanceur remplacés, fichiers corrects |
| Archive modifiée d'un octet | refusée (SHA-256) |
| Retour en arrière, deux fois | réussi, sauvegarde et réglages identiques (4 fichiers comparés) |
| EXE du mod abîmé, puis réparation | détecté, réparé |
| Sauvegarde écrasée, puis profil restauré | contenu identique à l'original |
| Dossier `Co-op` d'origine | identique avant et après |
| Installateur silencieux, puis désinstallation | raccourci et entrée Windows créés puis retirés ; fichier du joueur gardé |
| Lanceur ouvert, au repos | 57 Mo de mémoire, 0 s de processeur en 10 s |

## Version 0.9.0-beta.2, par les boutons de la fenêtre
Copie portable neuve, `PATH` réduit à Windows, vrai Savage Wind d'essai. Les boutons ont reçu la touche Espace, envoyée à leur fenêtre.

| Essai | Résultat |
|---|---|
| Tests automatiques | 80/80 |
| beta.1 installée, lanceur beta.2 ouvert | « Version 0.9.0-beta.2 disponible » |
| Mettre à jour, puis Réparer | réussis, profil copié avant chacun |
| JOUER, puis fermeture du jeu | jeu ouvert (4,6 Go), lanceur réduit, « jeu fermé (code 0) » |

Défaut corrigé : le lanceur n'annonçait pas la version plus récente livrée dans son propre dossier ; un joueur gardait l'ancien mod. Les lecteurs d'écran peuvent aussi actionner les boutons.

## Limites
- Essai de l'invité : le lanceur a été lancé avant l'hôte, car il refuse un second jeu sur le même PC. L'hôte venait de
  `run_multi.ps1`.
- L'invité et l'hôte étaient dans les menus, pas dans une partie commune.
- Clics de souris, Windows 10, PC sans outils de développement, SmartScreen, ouverture UPnP, règle de
  pare-feu, LAN, VPN et internet : non essayés.
- Mise à jour depuis GitHub : non essayée, aucune version n'est publiée.
