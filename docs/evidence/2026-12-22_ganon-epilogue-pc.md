# Ganon, Bête du Fléau, épilogue et sauvegarde étoilée sur PC (22 décembre 2026)

Niveau **E, assisté** : deux instances locales sur un PC (runs `s9-ganon` à `s9-ganon4`), version `6c1bbcf` puis les corrections ci-dessous. Tout ce qui
suit a été joué sur la version PC.

## Résultat

| Étape | J1 | J2 |
|---|---|---|
| Entrée du sanctuaire, scène de Ganon (`HyruleCastle/BossRoom0`) | vue | vue |
| Ganon, 8000 PV partagés, vie identique à chaque relevé (4172, 3710, 2306, 1628, 620, 0) | 3932 dégâts | 4068 dégâts |
| Phase 2 par rayons renvoyés au bouclier | oui | oui |
| Mort de Ganon | même seconde, sa scène | même seconde, sa scène |
| Présentation de la Bête, sous-titres de Zelda, Arc de lumière reçu | oui | oui |
| Bête du Fléau, 8 PV : mêmes points faibles allumés, vie partagée 8 → 0 | 8 flèches | présent, 0 flèche au but |
| Dernier œil (« Maintenant, Link ! C'est la fin ! ») et mort de la Bête | dernière flèche | partagée |
| Scène finale (`Demo147_0`), Zelda (`Demo148_0`), générique, plaine après le générique | ensemble | ensemble |
| Écran titre, sauvegarde automatique avec l'étoile | oui | oui |
| Partie étoilée rechargée : avant Ganon, Ganon vivant (règle du jeu d'origine), `GameClear` gardé | oui | oui |

Images : [mort de la Bête](2026-12-22_ganon-mort-bete-j1-j2.jpg),
[générique et épilogue](2026-12-22_ganon-epilogue-generique-j1-j2.jpg),
[étoile](2026-12-22_ganon-sauvegarde-etoilee-j1-j2.jpg).

## Joueur mort, absent ou en retard

Runs `s9-ganon2`, `s9-ganon3` et `s9-ganon4`, mêmes départs.

| Situation | Résultat |
|---|---|
| J1 meurt en phase 2 et recommence | Ganon garde sa vie entamée (3695) chez les deux |
| J1 recommence pendant que J2 se bat | J2 n'est pas interrompu par la scène d'entrée de J1 |
| J2 achève Ganon pendant que J1 regarde la scène d'entrée | J1 reçoit la mort de Ganon et atteint la Bête avec l'Arc de lumière |
| J2 coupé (programme arrêté) avant la Bête, J1 gagne seul | J1 a la fin, le générique et l'étoile |
| J2 revient avec sa sauvegarde d'avant Ganon | la fin lui est jouée, puis le générique ; sa sauvegarde a l'étoile |
| J1, déjà étoilé, se trouve à côté de J2 pendant ce rattrapage | il reste libre, J2 ne l'attend pas |
| J1 étoilé meurt en phase 2 contre Ganon | Ganon garde ses 3974 PV |
| J2 entre dans le sanctuaire alors que J1 combat déjà la Bête | Ganon meurt aussi chez lui, il voit la scène et rejoint J1 |
| Dernier coup pendant qu'un message d'aide est ouvert chez J2 | J1 ne l'attend pas ; la fin de J2 démarre à la fermeture |

Dans la liste de chargement, la sauvegarde étoilée affiche « Plateau du Prélude » et une date de novembre : c'est la
légende de la sauvegarde préparée, pas un lieu atteint pendant l'essai. Le fichier a bien été écrit à la fin du générique.

## Voix

Son enregistré, comparé aux fichiers du jeu par `voice_check.py` (1 = identique).

| Scène | Résultat |
|---|---|
| Présentation de la Bête (`Demo146_0`, `Demo146_1`) | voix françaises reconnues chez les deux joueurs, de 0,38 à 0,93 selon la réplique |
| Épilogue (`Demo148_0`), J1 | 0,79 à 0,91 en français, une réplique à 0,58 ; 0,13 au plus pour les répliques anglaises témoins |
| Mort de Ganon (`Demo145_0`) | non concluant (0,44 dans les deux langues) |
| Scène finale (`Demo147_0`) | non mesurable ainsi : son contenu dans la vidéo |

## Défauts trouvés
1. **Partie étoilée bloquée** (corrigé). En rechargeant la partie étoilée sans quitter le jeu, Ganon gardait les dégâts
   du combat gagné (BOSSKEEPHP) et la session le tenait pour mort (SESSIONKILLS). Les joueurs restaient dans une
   [arène vide](2026-12-22_ganon-defaut-arene-vide.jpg). Quand la Bête est battue, Ganon et la Bête repartent à neuf au
   chargement, et ces boss n'entrent plus dans la liste des ennemis tués de la session. Un rechargement en plein combat
   garde les dégâts. Vérifié dans le même processus : après une
   seconde victoire complète, Ganon revient avec 8000 PV et perd sa vie normalement.
2. **Joueur absent sans sa fin** (corrigé, vérifié en jeu). Il arrivait dans l'arène vide et la victoire attendait un
   moment qui ne venait jamais, car le jeu interdit la sauvegarde dans cette salle.
3. **Scène d'entrée rejouée en plein combat** quand un partenaire recommençait (corrigé, vérifié en jeu).
4. **Joueur étoilé entraîné dans la fin d'un partenaire** (corrigé, vérifié en jeu pour un joueur proche).
5. **Invitation clignotante** (corrigé, pas rejoué à distance). Un joueur à plus de 55 m de la Bête faisait créer et
   retirer le combat à chaque image (73 000 lignes de journal). La limite est de 400 m pour la Bête.

## Reste à prouver
- Joueur éloigné et connecté pendant le dernier coup.
- Fléaux du château et baisse initiale des PV de Ganon selon les créatures libérées.
- 3 joueurs et plus, réseau réel.

## Aides de pilotage
- Départ : sauvegardes Switch `ganon-bossroom0-arc-ancien`, à l'entrée haute du sanctuaire. Leurs quatre drapeaux
  `Die_PGanon*` étaient préparés : **les Fléaux du château et la baisse initiale des PV de Ganon ne sont pas exercés**.
- Objets donnés (`give`) : fées, flèches, épées à une main, boucliers d'Hylia, arcs.
- Téléportations écrites par les pilotes : autour de Ganon, autour de la Bête à 130 m, devant son front en l'air pour
  la dernière flèche. J2 a été sorti d'une position sous le sol due à une téléportation trop basse du pilote.
- Le retour de J2 utilise sa sauvegarde d'avant Ganon, remise en place à la main.
- Pilotes : `ganon_pilot.py`, `ganon_kit.py`, `beast_pilot.py`, `equip_bow.py`. Aucun ne touche la vie, les drapeaux ou les récompenses.

