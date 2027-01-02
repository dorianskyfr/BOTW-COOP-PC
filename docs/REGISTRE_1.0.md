# Registre des problèmes avant la 1.0

Ouvert le 1er janvier 2027, à partir de la rc.4.4 (commit `ddefe7b`, protocole 252). Ce fichier est la seule liste de référence. Un problème n'est clos que si sa preuve atteint le niveau exigé.

## Comment lire

- **Gravité** : P0 bloque la 1.0 ; P1 majeur ; P2 mineur.
- **État** : *corrigé prouvé* ; *corrigé non prouvé* (la correction existe, l'essai exigé manque) ; *ouvert* ; *non testé*.
- **Preuve**, du plus faible au plus fort : *code* (écrit et compilé), *auto* (test automatique), *simulé* (joueurs ou ligne simulés), *assisté* (vrais jeux sur un PC, pilotés par des commandes), *réel 1 PC* (joué à la main sur un PC), *réel 2 foyers*.
- **Sessions**, jamais mélangées : **S1** nuit du 29 au 30 décembre et **S2** après-midi du 30 décembre (rc.4.1, deux foyers) ; **S3** nuit du 31 décembre au 1er janvier (rc.4.4, par le relais). Pour les trois, **seul le journal de l'hôte existe**.

Le détail de S3 est dans [son relevé](evidence/2027-01-01_session-rc4.4.md).

## Session du 1er janvier 2027 (S3)

| N° | Sujet | Gravité | État | Ce que disent les journaux | Phase |
|---|---|---|---|---|---|
| B1 | Épines brûlées | P1 | corrigé non prouvé (rc.5, assisté) | Rien : le mod ne note pas les épines brûlées. Le journal ne confirme ni n'infirme. À reproduire **rc.5** : brûlées chez les deux, de près, de loin et après un retour | 2 |
| B2 | Icône de sauvegarde permanente | P0 | corrigé non prouvé (rc.4.3, assisté) | **Non confirmé chez l'hôte** : 127 apparitions, 127 disparitions, 16 s au plus. L'emblème du mode Expert, permanent et voulu par le jeu, avait été reconnu comme « la Triforce » en S1. À départager par une image de l'écran **rc.5** : 14 cas dans 196 journaux d’essai, icône du jeu restée après un chargement, tous rangés | 1 |
| B3 | Gardiens mobiles | P0 | partiel, assisté | Cause : rien de partagé au-delà de 120 m, et un Gardien passait pour calme en plein combat. Écart de 41 m ramené à 0,6 m en moyenne, aucun changement de joueur en combat (s342, s352, s362). Restent : pattes, parade, volants, Expert **rc.5** : pattes, parade, volants et tourelles essayés (s386, s387, s393). Reste : Expert | 2 |
| B4 | Korogus différents | P0 | corrigé non prouvé (assisté s312 à s314) | Les 6 Korogus trouvés par l'ami pendant S3 ont tous été crédités, jusqu'à 611 m. L'écart vient d'avant : le journal commun de l'hôte contient 13 Korogus, son compteur en affiche 17. Ceux d'avant le journal ne sont jamais envoyés | 2 |
| B5 | Ballon de Korogu invisible | P1 | corrigé non prouvé (rc.5, assisté) | La réussite passe (3 cibles à 1:08:02), pas l'apparition des cibles **rc.5** : cibles et coups partagés, vraies flèches | 2 |
| B6 | Sanctuaire de l'ami non compté | P0 | corrigé non prouvé (assisté s312 à s314) | Les sanctuaires finis par l'ami pendant S3 (023, 039, 044) ont été comptés. L'entraînement de Cocorico (099) est refusé exprès, car personnel. Ceux d'avant le journal commun ne partent jamais, comme B4 **rc.5** : sanctuaire fini pendant que l’ami est à 2 km, emblème reçu (s403) | 2 |
| B7 | Rappel des armes en attente trop petit | P2 | corrigé non prouvé (rc.5, assisté) | 179 « pas de place » dans le journal **rc.5** : icône et compteur agrandis, vus à l’écran (s397) | 2 |
| B8 | Ennemis vus d'un seul côté | P0 | corrigé non prouvé (assisté s350, s351) | Colisée : le jeu crée et supprime lui-même quatre variantes par emplacement, aussi sans coop. Les endormies prenaient les places des vrais ennemis dans le message : 5 oubliés avant, 0 après | 2 |
| B9 | Téléportation de sanctuaire différente | P0 | corrigé non prouvé (avec B6) | Même cause que B6 | 2 |
| B10 | Ami invisible dans le labyrinthe | P0 | corrigé non prouvé (assisté s331) | Sanctuaire 039. L'hôte tient le mécanisme de 2:23:31 à 2:26:31. L'ami arrive pendant ce temps. Son personnage n'est créé qu'à 2:26:31, quand l'hôte lâche : le mod ne crée rien tant que Link est « pris par un événement » **rc.5** : ami debout sur le labyrinthe, il suit le plateau (s394) | 2 |
| B11 | Ennemis différents après une mort | P0 | corrigé non prouvé (assisté s328 : bug reproduit ; s329 : 4 morts, 0 envoi) | 23 rechargements de l'hôte après une mort sont restés chez lui. Deux autres (3:41:10 et 3:41:42) ont été pris pour un rechargement volontaire et **envoyés à tout le groupe** : morts de 25 ennemis et 28 étapes de la partie oubliées. Cela arrive quand on meurt de nouveau juste après être revenu | 2 |

## Trouvé dans S3, non signalé

| N° | Sujet | Gravité | État | Preuve | Phase |
|---|---|---|---|---|---|
| N1 | Jeu figé pendant une sauvegarde automatique | P0 | corrigé non prouvé (assisté s330 : disque ralenti à 1,5 s, arrêt forcé) | 759 ms à 0:35:21 et 283 ms à 2:57:34, dans le code du mod, juste après une sauvegarde | 1 |
| N2 | Jeu figé 1,5 s avant une scène commune | P1 | réduit, non rejoué | Attente de l'ami ramenée de 1,5 à 0,8 s en sanctuaire ; 9 réponses sur 10 arrivent en 0,7 s ou moins | 2 |
| N3 | Ami disparu en entrant dans une autre zone | P0 | ouvert, diagnostic ajouté | 4:02:28, puis plus rien. Plantage, fermeture ou coupure : **impossible à savoir sans son journal** **rc.5** : toutes les absences des journaux de l’hôte sont expliquées ; le journal dit maintenant pourquoi un ami n’est pas affiché | 3 |
| N4 | Messages encore préparés pour un joueur parti | P1 | corrigé non prouvé (assisté s353, s354) | Plus d'effet bref préparé pour un joueur muet depuis 30 s : plus de 1 000 messages perdus en 75 s avant, 0 après | 3 |
| N5 | Coupure de 1,9 s, 69 % de pertes | P2 | corrigé prouvé | 2:34:43 : retour tout seul, rien de perdu dans le journal | — |
| N6 | « Rejoindre » refusé 27 fois sur 35 | P2 | corrigé non prouvé (assisté s359, s360) | La demande attend 8 s au lieu d'être refusée ; être essoufflé ne bloque plus | 3 |
| N7 | Mort en boucle au même endroit | P1 | corrigé non prouvé (rc.5.1, auto et assisté s431) | 17 morts notées chez l'hôte entre 3:29 et 3:45 ; il revient à côté du Lynel et meurt aussitôt. Causes : retour à côté de l'ami en plein combat, et sauvegarde de récompense écrite au milieu du combat, rechargée 8 fois | 2 |

## Partie du 1er janvier, 11 h 28 à 12 h 01 (S4), signalé par Dorian

Journal de l'hôte seulement, rc.4.4 des deux côtés. Détail : [relevé](evidence/2027-01-01_session-s4.md).

| N° | Problème | Priorité | État | Preuve et cause | Phase |
|---|---|---|---|---|---|
| B27 | Dialogue de Pru'ha bloqué | P0 | corrigé non prouvé | L'invité l'avait rencontrée seul, l'hôte non : deux branches de la même conversation, l'hôte attendait des réponses qui ne viendraient jamais. Cas reproduit (s317), puis conversation commune de bout en bout (s318). Manque : deux foyers | 2 |
| B28 | Lanternes bleues d'Élimith pas synchronisées | P0 | corrigé non prouvé | Le jeu recrée les lanternes éteintes quand on marche ; pris pour une extinction et envoyé à l'ami, deux fois en S4. L'extinction elle-même n'a pas été reproduite, la recréation oui (s315, s316). Seconde cause, vue en s319 : une lanterne allumée dans les secondes qui suivent sa recréation n'était annoncée à personne ; corrigé (s320). Manque : allumage à la torche en vraie partie, deux foyers | 2 |
| B29 | Encyclopédie non partagée | P1 | corrigé non prouvé | Rien ne la partageait. Fiches partagées, image officielle chez celui qui n'a pas pris la photo, vu à l'écran (s316). Gardée dans le fichier de sauvegarde et après rechargement (s321). Manque : deux foyers | 2 |
| N8 | Scène du four d'Élimith jouée deux fois chez l'hôte | P2 | corrigé non prouvé (rc.5, assisté) | S4, 783 s : `Demo363_0` rejouée pour l'ami, puis lancée par le jeu lui-même **rc.5** : une fois chez chacun (s383, s392) ; doublon complet non reproduit sans la correction | 2 |

## Sessions rc.4.1 (S1 et S2)

Aucun n'est clos : il manque à tous l'essai réel. « Sans signalement en S3 » veut dire que la situation n'a pas été signalée, pas qu'elle est validée.

| N° | Sujet | Gravité | État | Meilleure preuve | Ce qui manque | Phase |
|---|---|---|---|---|---|---|
| B12 | Ping qui ne se supprime pas | P1 | corrigé non prouvé | assisté | Après une reconnexion | 3 |
| B13 | Fenêtre de butin partagé | P1 | corrigé non prouvé | assisté ; S3 montre la fenêtre pour les noix Korogu | Quantité, son, plusieurs à la fois | 1 |
| B14 | Rubis pour chacun | P0 | corrigé non prouvé | assisté ; achat et vente chez Terry (s408) | Rubis libres | 1 |
| B15 | Ralentis personnels | P1 | corrigé non prouvé | assisté | Deux esquives à la fois, arc, parade | 2 |
| B16 | Coffres qui s'envolent | P1 | corrigé non prouvé | assisté ; S3 : ballons d'octoroks rendus propres à chacun à 3:16 et 3:27 | Essai réel | 2 |
| B17 | Physique des sanctuaires | P0 | corrigé non prouvé | assisté (033, 099) | Boule, plateformes, rotations, Polaris | 2 |
| B18 | Joystick double | P1 | corrigé non prouvé | auto, assisté | Manette réelle, Steam Input | 4 |
| B19 | Plantages et saccades | P0 | ouvert | S3 : 4 h 05 sans plantage de l'hôte, mais N1 et N2 | N1, N2, N3 | 1 à 3 |
| B20 | Voyageurs qui se téléportent | P1 | corrigé non prouvé | assisté | À cheval, marchands, villages | 4 |
| B21 | Chevaux des amis | P1 | corrigé non prouvé | assisté | Écurie, mort, autre région, propriétaire parti | 4 |
| B22 | Entraînement de Cocorico | P1 | corrigé non prouvé | assisté ; S3 : refus du partage confirmé | Esquives et parades à la manette | 4 |
| B23 | Attaque de poules | P1 | corrigé non prouvé | assisté | Arrivée pendant l'attaque | 4 |
| B24 | Barrière pour qui arrive après | P0 | corrigé non prouvé | assisté (033) | Après mort, reconnexion, validation complète | 2 |
| B25 | Sons et effets | P1 | non testé | code | Écoute comparée à deux | 4 |
| B26 | Diagnostic | P1 | corrigé non prouvé | S3 : journal complet et exploitable de 4 h chez l'hôte | Journal de l'invité ; épines, cibles Korogu, scènes trop longues | 1 |

## Limites connues des rc.4.2 à rc.4.4

| N° | Sujet | Gravité | État | Phase |
|---|---|---|---|---|
| L1 | Récompense de quête comptée deux fois dans le sac commun | P0 | corrigé non prouvé (rc.5, auto et assisté s375, témoin s376) | 1 |
| L2 | Plantage juste après une récompense | P0 | corrigé non prouvé (rc.5, auto et assisté s377 à s408, témoin s399). Achat et vente compris. Restent perdues les 2 ou 3 dernières secondes | 1 |
| L3 | Coop coupée, plantage pendant une sauvegarde : butin dû perdu | P1 | corrigé non prouvé (rc.5.1, auto ; assisté s377, s426 avec coop). Coop coupée : tests automatiques seulement | 1 |
| L4 | Registre d'avance laissé par un arrêt brutal, utilisé par une autre sauvegarde | P1 | corrigé non prouvé (rc.5.1, auto) | 1 |
| L5 | Sauvegarde automatique bloquée 25 s, vue une fois | P1 | ouvert | 1 |
| L6 | Plantage du sanctuaire 040 | P0 | corrigé non prouvé, jamais reproduit | 2 |
| L7 | Saccade de 40 à 150 ms à l'arrivée d'un ami | P2 | ouvert | 2 |
| L8 | Coût du mod : 0,45 ms par image en médiane en S3, objectif 0,3 | P2 | ouvert | toutes |
| L9 | Arrivée d'une sauvegarde abîmée ou incompatible | P0 | non testé | 1 |
| L10 | Départ ou plantage de l'hôte | P0 | décidé : comportement actuel gardé pour la 1.0, reprise par un invité après | 3 |
| L11 | Joueurs derrière un CGNAT | P1 | le relais existe et a porté S1 à S3 ; décidé : gardé tel quel | 3 |
| L12 | Messages d'erreur du lanceur | P1 | non testé cas par cas | 3 |
| L13 | Cadeaux entre joueurs, coupés | P2 | décidé : restent coupés pour la 1.0 | 4 |
| L14 | Jeu arrêté en combat : réponse jamais écrite du maillage de navigation | P0 | corrigé non prouvé (rc.5, assisté s411, témoin s412, s413) | 1 |
| L15 | Gel de 1 à 2 s pendant une sauvegarde quand le disque est lent (reçu des dons attendu par le jeu) | P2 | corrigé non prouvé (rc.5.1, auto, assisté s422 avec un disque ralenti de 700 ms, témoin s423) | 3 |
| L16 | Ennemi qui change de joueur sans arrêt près d'un guetteur, ou juste rendu (337 fois pour un Moblin, journal réel) | P1 | corrigé non prouvé (rc.5.1, code relu) ; le décalage à l'écran n'a pas été rejoué | 2 |
| L17 | Ennemis « Dark » du Colisée créés et retirés sans arrêt (6 840 fois, journaux réels) | P2 | ouvert : on ne sait pas qui les retire, le jeu ou le mod. Aucune correction sans cause | 2 |
| L18 | Plantage pendant qu'une fenêtre « nouvel objet » est ouverte : ce qui vient d'être ramassé manque (s425, 2 objets) | P2 | ouvert, limite connue de la copie anti-plantage | 3 |

## Jamais joué

Phase 4. Chaque ligne finit jouée à plusieurs, ou écrite comme limite de la 1.0 : cheval mort ou à l'écurie ; arbre recoupé ; appareil photo ; Lithoroks ; purification de Naydra ; écailles de dragon ; œil de Stalhinox ; armure achetée à deux ; fin de l'Épreuve de l'épée ; suite de l'Ode aux Prodiges ; régénération en Expert sur plusieurs ennemis ; un sanctuaire entier de chaque type, proches et éloignés ; huit vrais joueurs.

## Ordre des corrections

1. **Phase 1, données** : N1 et L5 d'abord, car toutes les transactions passent par la sauvegarde ; puis L2, L1, L3, L4, L9, B2.
2. **Phase 2, session S3** : B11 d'abord, car une mort mal reconnue fausse tous les essais d'ennemis ; puis B8 et B3. B4, B6 et B9 ensemble, par le même rattrapage ; puis B10, B5, B1, N2, N7, B7.
3. **Phase 3, réseau** : N4, N3, puis les dossiers L10 et L11, avec arrêt pour décision.
4. **Phase 4** : contenu, puis dossier L13, avec arrêt pour décision.
5. **Phase 5** : gel, campagne, rapport GO / NO-GO. La 1.0 n'est pas publiée sans l'accord de Dorian.

Versions prévues : rc.4.5 « données et sanctuaires », rc.4.6 « ennemis et réseau ».

## Ce que seul Dorian peut apporter

- Le journal de l'invité pour S3 (lanceur de l'ami, « Exporter »). Il conditionne N3 et la moitié « chez lui » de B1, B5 et B8.
- Une photo de l'icône du problème B2.
- Les parties entre deux foyers, la manette réelle et l'installation neuve par quelqu'un d'autre.
