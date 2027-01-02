# Matrice de validation — BOTW Seamless Coop natif

Niveaux, dans l'ordre :
- I : implémenté
- C : compilé
- A : tests automatiques
- S : simulation
- E : essai en jeu assisté, avec outils de pilotage documentés
- M : essai manuel
- L : LAN
- V : VPN
- ✔ : validation complète

« — » : pas encore atteint.

## Niveau exigé pour la 1.0

L'état de chaque problème est dans le [registre](REGISTRE_1.0.md). Cette matrice donne le niveau de preuve de chaque fonction.

| Domaine | Niveau exigé |
|---|---|
| Sauvegardes, achats, récompenses, butin, rubis | A, avec arrêts forcés, et partie réelle entre deux foyers |
| Ennemis, Gardiens, mort et retour | E à deux, et partie réelle entre deux foyers |
| Sanctuaires, Korogus, téléportation, rattrapage | A et E, et partie réelle entre deux foyers |
| Coupure, retour, longue partie | S et E, trois heures, et partie réelle entre deux foyers |
| Lanceur et installation neuve | A, et installation par une personne qui n'a jamais eu le mod |
| Contenu rare (dragons, DLC, appareil photo…) | M à deux, sinon écrit comme limite dans les notes de version |

Une fonction de Savage Wind Co-op dont le code existe reste à « C » tant qu'aucun essai ne l'a montrée. Les essais L, V et multi-PC sont réservés à Dorian.

## Candidate rc.5.1 (2 janvier 2027)

Deux jeux sur un PC, **mode Expert**. Détail : [relevé](evidence/2027-01-02_rc5.1.md).

| Fonction | Niveau | Ce qui manque |
|---|---|---|
| Sauvegarde sans attendre le disque | A, E (disque ralenti) | Un vrai disque lent, deux foyers |
| Arrêt brutal pendant une sauvegarde, coop active | A, E (4 arrêts) | Partie réelle, deux foyers |
| Registre d'une seule sauvegarde, coop coupée | A | Tout essai en jeu |
| Retour après une mort près d'un ennemi | A, E (Lynel) | Partie réelle, deux foyers |
| Ennemis qui ne changent plus de joueur sans arrêt | C, relu | Le même combat rejoué |

## Candidate rc.5 (2 janvier 2027)

Deux jeux sur un PC, mode Normal. Détail : [relevé](evidence/2027-01-02_rc5.md).

| Fonction | Niveau | Ce qui manque |
|---|---|---|
| Épines brûlées, cibles à ballons des Korogus | E | Deux foyers |
| Objets rendus après un plantage, achat et vente compris | A, E (arrêts forcés) | Partie réelle, deux foyers |
| Plat offert : jamais chez les deux | A, E (arrêt forcé) | Deux foyers |
| Récompense de quête, sac commun | A, E | Deux foyers |
| Scène du four d'Élimith | E | Vraie torche, deux foyers |
| Armes en attente : icône, compteur, place libérée | E | Deux foyers |
| Icône de sauvegarde | E | Une photo si elle reste encore |
| Gardien mobile : pattes et parade | E | Expert, deux foyers |
| Gardiens volants, tourelles | E | Expert, deux foyers |
| Labyrinthe, ami debout dessus | E | Deux foyers |
| Sanctuaire fini, ami dans une autre région | E | Deux foyers |
| Cheval monté puis descendu, vu par l'ami | E | Cheval mort, cheval à l'écurie |
| Pourquoi un ami n'est pas affiché (journal) | E | Journaux de deux foyers |

## Candidate rc.4.6 (1er janvier 2027)

Deux jeux sur un PC, mode Normal. Détail : [relevé](evidence/2027-01-01_rc4.6.md).

| Fonction | Niveau | Ce qui manque |
|---|---|---|
| Marche des Gardiens, même joueur en combat | A, E | Pattes, parade, Expert, deux foyers |
| Gardiens volants | A | Tout essai en jeu |
| Ennemis du Colisée | E | Combat à la main, Expert, deux foyers |
| Rejoindre un ami essoufflé ou en l'air | E | Deux foyers |
| Messages pour un joueur absent | E | Trois joueurs, deux foyers |
| Ligne lente, coupures, endurance d'1 h | S, E | Endurance de 3 h, deux foyers |

## Candidate rc.4.5 (1er janvier 2027)

Deux jeux sur un PC, mode Normal. Détail : [relevé](evidence/2027-01-01_rc4.5.md).

| Fonction | Niveau | Ce qui manque |
|---|---|---|
| Lanternes d'Élimith, rencontres, encyclopédie | A, E | Torche à la main, deux foyers |
| Korogus et sanctuaires d'avant le journal | A, E | Deux foyers |
| Labyrinthe à bille, ami qui arrive | E | Deux foyers |
| Seconde mort, non transmise | A, E | Deux foyers, Expert |
| Retour de l'hôte après un plantage | A, E | Deux foyers |
| Sauvegarde sur un disque lent, arrêt forcé | E | Vrai disque lent |

## Base Savage Wind Co-op 0.6.9.5 (sans modification)
| Fonction | Niveau | Preuve | Remarques |
|---|---|---|---|
| Compilation du dossier Co-op | C | [phase 2](evidence/2026-12-20_phase2-compilation-tests.log) | |
| Protocole UDP (handshake, ordre, sessions, validation) | A | idem | 20 modes de `test_coop_net` |
| Multijoueur 3+ joueurs (ids, relais, monde fusionné, cibles, objets) | A | idem | Simulé en loopback, pas en jeu |
| Gardiens, à terre, Bête, Yiga, sanctuaires et Koroks, idempotence, orbes | A | idem | Tests ciblés |
| Lancement solo et arrivée dans le monde | E | [phases 2–3](evidence/2026-12-20_phase2-3-lancement-et-instances-locales.md) | Entrée scriptée et téléportation de test ; 60 FPS sur la 3070 |
| 2 instances locales en coop (connexion, état, étiquettes) | E | idem | Ennemis, objets, heure et météo pas encore observés |
| Écran partagé | — | | Phase 3 |
| 3 instances locales | E | idem | Connexion et relais vus ; environ 51 FPS pour les fenêtres en arrière-plan |
| 4 instances locales | — | | Pas lancées : environ 26 Go de RAM nécessaires |
| Voix de proximité | — | | |

## Ajouts Seamless (phase 4 et suivantes)
| Fonction | Niveau | Preuve |
|---|---|---|
| Lanceur Windows : installation, lancement, mise à jour locale, réparation, retour en arrière | A, E (un PC) | [lanceur](evidence/2026-12-22_lanceur-windows.md) |
| Identité persistante (G7) : identifiant durable, roster, reconnexion dans un autre emplacement | E | [récompenses et identités](evidence/2026-12-20_g4-g7-recompenses-identites.md) |
| Identifiant de partie par profil, journaux Normal / Expert | E (Normal), E (Expert, nouvelle partie et reprise) | idem ; [mode Expert](evidence/2026-12-26_mode-expert.md) |
| Étapes collectives de quêtes (G1–G3) : journal, rattrapage, reconnexion, rechargement, objet remis | E | [casque du Tonnerre](evidence/2026-12-20_seamless-progression-casque.md) |
| Protocole propre au fork (249), refus de l'upstream | A | idem (21 modes réseau) |
| Plateau du Prélude à deux : 4 modules, 4 sanctuaires, 4 emblèmes chacun, vieillard, statue, scène du roi, paravoile, sortie, reprise | E (2 instances) | [relevé](evidence/2026-12-25_plateau-a-deux.md) |
| Coopération libre : décor cassé et ennemis morts communs, coffre et butin propres à chacun | A, E (2 instances) | [relevé](evidence/2026-12-25_cooperation-libre.md) |
| Coopération libre : étapes d'histoire propres à chacun, rien de perdu après une mort | A, E (scène du roi, 2 instances) | idem ; un sanctuaire terminé par un seul joueur n'est pas joué |
| Vêtements et cheveux du partenaire gardés contre une Ombre de Ganon | E (Rudania, 2 instances) | [cause mémoire](evidence/2026-12-25_tenues-et-memoire.md) ; victoire complète et autres Ombres non jouées |
| Palissades et décors fixes cassés pour tous (BREAKMORE) | A, E (palissades) | idem ; les autres décors ne sont pas joués |
| Registre des échanges et calcul de reprise par sauvegarde (G6) | A | [fichiers synthétiques](evidence/2026-12-20_g6-registre.md) |
| Marqueur G6 après sauvegarde manuelle | E | [Medoh, deux profils](evidence/2026-12-21_sprint3.md) |
| Encodage et filtrage des messages G6 | A | [tests du format](evidence/2026-12-21_sprint3.md), aucun don réel |
| Rattrapage intérieur des quatre Créatures | E | [essais locaux](evidence/2026-12-21_sprint3.md), libérations non testées |
| Entrée de la salle de Ganon | E | [BossRoom0](evidence/2026-12-21_sprint3.md), [Ganon et épilogue](evidence/2026-12-22_ganon-epilogue-pc.md) |
| Décision de reprise de la fin après interruption | A | [prédicat G5](evidence/2026-12-21_sprint3.md) |
| Remise du masque par J2 sans objet, retrait chez J1, autosauvegardes et rechargement | E | [Riju sur PC](evidence/2026-12-21_riju-catalogue.md), distance de 17 m |
| Lecture du sac et identification des cinq familles G6 | E | [Catalogue local](evidence/2026-12-21_riju-catalogue.md), aucun transfert |
| Riju à 1 692 m, rechargement antérieur et nouvelle sauvegarde | E | [huit indicateurs et inventaires](evidence/2026-12-21_riju-distance.md) |
| Don depuis le menu, transport et application aux inventaires en jeu (G6), désactivé par défaut | E (2 joueurs) | [dons](evidence/2026-12-22_g6-dons.md) |
| Sauvegardes successives justes, y compris quand l'hôte sauvegarde pour tous | E (2 joueurs, avec et sans correctif) | [sauvegardes figées](evidence/2026-12-22_sauvegardes-figees.md) |
| Réceptacle et pouvoir de Prodige (G4) pour un joueur éloigné ou arrivé plus tard | E (Rudania, Ruta, Medoh) | [récompenses et identités](evidence/2026-12-20_g4-g7-recompenses-identites.md), [Ruta et Medoh](evidence/2026-12-21_ruta-medoh-liberations.md) |
| Libération collective jouée sur PC (unité centrale, scènes, joueur dans la Créature, joueur éloigné, sauvegarde, rechargement) | E (Ruta à 3, Medoh à 2) | [Ruta et Medoh](evidence/2026-12-21_ruta-medoh-liberations.md), Fléaux vaincus sur Switch |
| Rang des Créatures libérées propre à chaque partie (`Find_4Relic_*Clear`) | E | idem |
| Ombre d'eau vaincue sur PC : PV partagés, coup final unique, mort et victoire chez les deux, réceptacle individuel, Annuler, unité centrale, Prière de Mipha, sauvegarde, rechargement | E (2 instances) | [Ombre d'eau](evidence/2026-12-21_ombre-eau-pc.md), joueur absent ou reconnecté non testé |
| Maintien dans la Créature quand le partenaire la quitte (Seamless) | E | idem |
| Réponse « occupé » après 5 s lors d'une scène partagée | C, A | idem |
| Ombre de vent vaincue sur PC : PV partagés (450 + 350), coup final unique, mort chez les deux, réceptacle individuel, Annuler, libération, Rafale de Revali (×1 chacun, utilisée), sauvegarde, rechargement | E (2 instances) | [Ombre de vent](evidence/2026-12-21_ombre-vent-pc.md), joueur absent ou reconnecté non testé |
| Autorité stable des Fléaux et de Ganon (BOSSLOCK) : un porteur pour le combat, migration sur indisponibilité, invité porteur sans figeage | C, A, E (Medoh) | idem, déconnexion volontaire non testée |
| Dégâts d'un Fléau ou de Ganon gardés après le chargement d'une sauvegarde (BOSSKEEPHP) | C, A, E | [Ganon et épilogue](evidence/2026-12-22_ganon-epilogue-pc.md) : mort et reprise en plein combat, vie gardée. Remise à neuf après la victoire |
| Lune de sang commune : décision de l'hôte, scène native et voix chez chacun, report (dialogue, sanctuaire), rattrapage après une absence | C, A, E (2 et 3 instances) ; ennemis, coffres et minuit naturel non contrôlés | [relevé](evidence/2026-12-22_lune-de-sang-et-voix-de-zelda.md) |
| Voix de Zelda entendue par tous, à toute distance (ZELDACALL) | C, A, E (première créature divine, 2 instances) ; quatre créatures : C, A | idem |
| Pas de téléportation après une mort loin du partenaire (REVIVENEAR) | C, E (2 instances) | idem |
| Invitations aux combats scénarisés : bannière, Rejoindre (Bas, `coop fight join` ou menu co-op « Combats en cours »), liste `coop fights`, Ignorer, aucune aspiration à plus de 30 m, demande reprise après 20 s | C, A, E partiel (2 instances : scénarios 1, 3 avec victoire de l'arrivant, 5, 7, « plus tard » et ligne du menu) | [Invitations](evidence/2026-12-21_invitations-combats.md), rendu visuel du menu non capturé, reconnexion, 3 à 4 joueurs et deux combats simultanés non testés |
| Fin du jeu et sauvegarde étoilée (G5) : victoire collective, joueur mort, en retard ou absent | C, A, E assisté (2 instances) | [Ganon et épilogue](evidence/2026-12-22_ganon-epilogue-pc.md). Joueur éloigné et connecté au dernier coup : pas essayé |

## Histoire principale (phase 5)
| Étape | Niveau |
|---|---|
| Plateau du Prélude, 4 runes, paravoile | voir plus haut (2 instances) |
| Cocorico : Impa | E assisté ([relevé](evidence/2026-12-23_dialogues-et-regles.md)) |
| Elimith, souvenirs | — |
| Sanctuaires, tours | Partage : E assisté ([progression](evidence/2026-12-27_progression-propre-et-sanctuaires.md)). Parcours des 120 sanctuaires : — |
| Ruta : combat ; assaut avec Sidon, orbes communes, chute et retour | E assisté ([relevé](evidence/2026-12-21_ombre-eau-pc.md), [assaut](evidence/2026-12-27_assaut-ruta.md)) |
| Énigmes à plusieurs pièces réparties entre les joueurs (joyaux, géants, héroïnes…) | E assisté pour les joyaux ([relevé](evidence/2026-12-27_pieces-partagees.md)) ; les autres : test automatique |
| L'Ode aux Prodiges : épreuve de la Tétralame Mort-Subite (prise de l'épée, abandon, fin dans le dernier sanctuaire) | E assisté ([relevé](evidence/2026-12-27_epreuve-mort-subite.md)). Camps, parcours des sanctuaires et suite de la quête : — |
| Épée de légende retirée par chacun ; Épreuve de l'épée, parties 1 et 2 | A, E assisté, 2 instances ([relevé](evidence/2026-12-27_epee-de-legende-et-epreuve.md)). Ennemis vaincus par commande. Partie 3 : commencée, pas finie |
| Ennemi renforcé tué ensemble : mort chez tous, et après la mort et le rechargement de l'hôte | A, E assisté, 3 instances ([relevé](evidence/2026-12-27_ennemis-renforces.md)) |
| Huit places occupées, 60 s | Simulé en partie : 3 vrais jeux et 5 joueurs simulés ([relevé](evidence/2026-12-27_huit-joueurs.md)) |
| Prière de Mipha utilisée par chacun, tir de Gardien | E assisté, 2 instances ([relevé](evidence/2026-12-27_priere-de-mipha.md)) |
| Mode Expert : réserve de vie des ennemis commune | A, E assisté, 2 instances ([relevé](evidence/2026-12-27_reserve-expert.md)). Un seul type d'ennemi ; à trois joueurs et boss : — |
| Courses et épreuves qui peuvent échouer (phoques, Gaman, camp goron, bouclier de Kolog, Oaki) | Partage : E assisté ([relevé](evidence/2026-12-27_essais-en-cours.md)). Courues : — |
| Medoh : combat, libération, Rage de Revali | E assisté ([relevé](evidence/2026-12-21_ombre-vent-pc.md)) |
| Rudania : combat, libération, Bouclier de Daruk utilisé, relance | E assisté ([relevé](evidence/2026-12-22_ombre-feu-pc.md)) |
| Naboris : combat, libération, Colère d’Urbosa utilisée, relance ; assaut avec Riju, pattes communes | E assisté ([relevé](evidence/2026-12-23_naboris-liberee.md), [assaut](evidence/2026-12-27_assaut-naboris.md)) |
| Pouvoirs des Prodiges | Colère d’Urbosa utilisée par chacun : E assisté ([relevé](evidence/2026-12-23_naboris-liberee.md)). Autres : — |
| Château, Ganon, Bête du Fléau | Ganon et Bête : E assisté. Fléaux du château : [Ombre du vent battue, reprise après une mort](evidence/2026-12-26_chateau-ombres.md) E assisté ; [feu](evidence/2026-12-26_chateau-feu-foudre.md) et [foudre](evidence/2026-12-27_chateau-foudre.md) et [eau](evidence/2026-12-27_chateau-eau.md) battues, E assisté ; la baisse initiale des PV : — |
| Épilogue, générique, sauvegardes étoilées | E assisté (2 instances) |

## Dialogues et règles (0.9.0-beta.4)
| Fonction | Niveau | Preuve |
|---|---|---|
| Accord de tous avant un dialogue important | E assisté, 2 instances | [relevé](evidence/2026-12-23_dialogues-et-regles.md) |
| Dialogues lancés par la carte : Sidon (pont, domaine), audience et remerciements du roi Zora, Impa, Riju ; joueur qui ne répond pas ou qui part | E assisté, 2 à 4 instances, points préparés | [relevé](evidence/2026-12-25_dialogues-lances-par-la-carte.md) |
| Scène automatique retenue (Dorefah) | E assisté, 2 instances | idem |
| Déconnexion pendant l'attente | E assisté, 2 instances | idem |
| Règles du lanceur activées et désactivées | E assisté, 2 instances | idem |
| Dialogues à trois joueurs et plus | A | `test_coop_talk` |

## Fiabilité (2026-12-26, bêtas 10 et 11)
| Fonction | Niveau | Preuve | Remarques |
|---|---|---|---|
| Événements durables sans perte, 2 à 8 joueurs, pertes et gel | S | [audit](evidence/2026-12-26_audit-fiabilite.md) | Un PC, latence et pertes ajoutées |
| Journal réparé après une panne, écriture atomique | A, E | idem | 12 arrêts forcés en test, un journal abîmé exprès en jeu |
| Rattrapage après trois arrêts brutaux du jeu | E | idem | Journal préparé, 26 récompenses sur 26 |
| Récompense reçue en menu ou juste après un chargement | E | idem | Avec des joueurs simulés |
| Partages mélangés de trois joueurs et plus | A, E | idem | Avec des joueurs simulés |
| Objet ramassé à deux, plat donné à un joueur parti | E | idem | Avec un joueur simulé |
| Hôte avec huit joueurs | S | idem | Deux vrais jeux et six simulés, 60 images/s |
| Château : Ombre de feu, puis foudre qui apparaît | E | [château](evidence/2026-12-26_chateau-feu-foudre.md) | |
| Château : Ombre de foudre vaincue à deux, puis Ganon ; morts pendant et après | E assisté | [foudre](evidence/2026-12-27_chateau-foudre.md) | Une maison |
| Château : Ombre d'eau vaincue à deux, puis l'Ombre de feu ; morts pendant et après | E assisté | [eau](evidence/2026-12-27_chateau-eau.md) | Une maison |
| Retour d'un joueur dont la place a été rendue | A, E | [1.0](evidence/2026-12-26_production-1.0.md) | Un vrai invité figé, un joueur simulé à sa place |
| Copie d'étape sans récompense remplacée par la copie entière | A, E | idem | 2 vrais jeux, 2 joueurs simulés |
| Plat donné pendant une reconnexion | A | idem | En jeu : dons normaux et croisés seulement |
| Endurance, 8 joueurs, 25 min | S | idem | Aucun vrai jeu |
| Sauvegardes après 7 arrêts forcés | E | idem | Coupure de courant non couverte |
| Coffre et contenu reçus ensemble : menu, mort, ancienne sauvegarde, ouverture simultanée, coupure de 31 s | A, E (2 instances) | [coffres](evidence/2026-12-26_coffres-et-duplications.md) | Points préparés |
| Un seul emblème par joueur au sanctuaire | A, E (2 instances) | [coffres](evidence/2026-12-26_coffres-et-duplications.md) | Un sanctuaire, invité en menu |
| Inventaire partagé : coffre ouvert à deux ou de loin ; petites clés | A, E (2 instances) | [coffres](evidence/2026-12-26_coffres-et-duplications.md), [un seul sac](evidence/2026-12-26_un-seul-sac.md) | En jeu : rubis et petite clé ouverts à deux ; de loin : test |
| Inventaire partagé : ancienne sauvegarde choisie, ou reprise après un plantage | A, S (4 joueurs), E (2 et 3 instances) | [un seul sac](evidence/2026-12-26_un-seul-sac.md) | Objets et achat posés par l'outil de test ; nouveau joueur arrivé entre-temps : joué à 3 |
| Même objet pris au même instant (plante, fruit, poisson posé par la carte) | A, E (2 et 3 instances, retard simulé) | [ramassage simultané](evidence/2026-12-27_ramassage-simultane.md) | Une seule chose avec un sac commun ou un butin unique, une chacun sinon |
| Sac commun : gains et pertes rapprochés | A, E (2 et 3 instances, 5 % de pertes simulées) | idem | Sacs égaux, plats compris ; coupures de 12 s, 45 s et 2 min ; épuisement au même instant ; Korogu commun |
| Longue partie : 41 min à trois jeux sur un PC, coût du mod | E assisté (3 instances, ligne simulée) | [relevé](evidence/2026-12-27_longue-partie-et-cout.md) | Pas une vraie partie ; internet non essayé |
| Épée et bouclier tombés à la mort | A, E (2 instances) | idem | Plus copiés chez le partenaire |
| Mort sur l'Île Finalis : sac gardé, sac de l'ami intact | A, E (2 instances) | [épreuves](evidence/2026-12-26_epreuves-et-achats.md) | Épreuve pas menée au bout ; Épée de légende et DLC pas joués |
| Après une mort : achats et cadeaux uniques, emblèmes et noix dépensés | A, E (2 instances) | [épreuves](evidence/2026-12-26_epreuves-et-achats.md) | Une vraie prière, le reste posé par commande |
| Ganon avec aucune, trois ou quatre Créatures libérées, et joueurs différents en coopération libre | A, E assisté (2 instances) | [variantes](evidence/2026-12-27_ganon-variantes.md) | Drapeaux posés par commande ; trois : arrivée de Ganon seulement ; une ou deux pas jouées |
| Sanctuaires cachés, tours, chasses du DLC : partage à distance et après une absence | A, E assisté (2 instances) | [progression](evidence/2026-12-27_progression-propre-et-sanctuaires.md) | Drapeaux posés par commande |
| Fées, épreuve de l'Épée, cœurs des Bêtes propres à chacun | A, E assisté (2 instances) | [progression](evidence/2026-12-27_progression-propre-et-sanctuaires.md) | Drapeaux posés par commande |
| Jeu tué 3 s après une récompense | E assisté (2 instances) | [progression](evidence/2026-12-27_progression-propre-et-sanctuaires.md) | Pas de coupure de courant réelle |
| Coupure de 20 s en plein combat (Hinox, Bokoblin, Ombre du vent) et retour après une mort contre Ganon | A, E assisté (2 et 3 instances, ligne lente simulée) | [coupure en combat](evidence/2026-12-27_coupure-en-combat.md) | Ombres du DLC non couvertes |
| Butin d'ennemi pour chacun, à toute distance, une seule fois | A, E assisté (2 et 3 instances, ligne lente simulée) | [relevé](evidence/2026-12-29_partie-reelle.md) | Arme prise pendant que l'ennemi la tient chez l'autre : pas essayée ; fagot de flèches : pas essayé |
| Sanctuaires, coffres, Korogus à toute distance ou absent | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Épreuve de force et sanctuaire caché pas rejoués |
| Ennemis morts qui restent morts, retour à la Lune de sang | A, E assisté (2 et 3 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Lune lancée par commande |
| Ennemis sous le sol | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Cas exact de la partie réelle pas reproduit |
| Tonneaux, bombes rondes et carrées | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) |  |
| Scène vue ensemble, pages tournées ensemble | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Une scène de tour |
| Radeau et plaque avec deux joueurs dessus | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Feuille Korogu de l'invité pas essayée |
| Retour après une mort : une seule arrivée | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) |  |
| Feux, marmites et marqueurs après mort et coupure | A, E assisté (2 instances, coupure simulée) | [relevé](evidence/2026-12-29_partie-reelle.md) |  |
| Plats gardés après une mort | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Une noyade |
| Bloc Cryonis brisé par l'ami | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Un sanctuaire |
| Cinetis : coups des deux joueurs | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) | Un sanctuaire |
| Journal de diagnostic, touche F4 | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_partie-reelle.md) |  |
| Envoi des rapports, tableau de bord | A, E assisté (serveur local) | [relevé](evidence/2026-12-29_partie-reelle.md) | Serveur jamais mis en ligne, image Docker jamais construite |
| Partie réelle de l'hôte et d'un ami en rc.2 | M | [relevé](evidence/2026-12-29_partie-reelle.md) | A révélé les défauts corrigés dans la rc.3 ; la rc.3 reste à jouer entre deux maisons |
| Dragons au même endroit chez tous | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Nedrac seulement, appelé par commande. Trois jeux : [rc.4](evidence/2026-12-29_rc4.md). Purification de Naydra et écailles : pas essayées |
| Passages ouverts (murs, rochers) pour tous, même loin ou absent | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Glace fondue : pas essayée |
| Yeux de malice | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Détruits par commande, jamais par une vraie flèche ; Créatures divines pas essayées |
| Lanternes bleues | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Allumées par commande |
| Météo par région | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Deux climats seulement |
| Menu ouvert en vol, en nage ou en escalade | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) |  |
| Moto, fourneau antique : débloqués pour tous | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Étape posée par commande chez l’hôte, jamais jouée |
| Appareil photo et tablette : débloqués pour tous | A | [relevé](evidence/2026-12-29_rc3.5.md) | Pas essayé en jeu : les deux sauvegardes les avaient déjà |
| Statue maléfique : chacun la sienne | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc3.5.md) | Étape posée par commande |
| Cheval appelé reconnu comme le sien | A | [relevé](evidence/2026-12-29_rc3.5.md) | Pas essayé en jeu : aucun cheval enregistré dans la sauvegarde |
| Même armure achetée par deux joueurs (sac commun) | A | [relevé](evidence/2026-12-29_rc3.5.md) | Pas essayé en jeu |
| Objet posé, pris par l’ami, puis vieille sauvegarde ou arrêt brutal | A, E assisté (2 et 3 instances) | [relevé](evidence/2026-12-29_rc4.1.md) | Une arme à la fois ; mort et épreuve : tests automatiques seulement |
| Point faible des Lithoroks chez l’invité (repris de Savage Wind Co-op) | A | [relevé](evidence/2026-12-29_rc3.5.md) | Essayé par ses auteurs, pas par nous |
| Sac commun : place perdue après une longue coupure, changements rejoués | A, E assisté (2 instances, joueur simulé dans la place) | [relevé](evidence/2026-12-29_rc4.md) | Cœur, endurance, emplacements et armure améliorée : tests automatiques seulement |
| Sac commun changé par trois joueurs à la fois | E assisté (3 instances) | [relevé](evidence/2026-12-29_rc4.md) | Un seul objet |
| Don, jeu arrêté juste après chez celui qui donne ou qui reçoit (coupé par défaut) | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc4.md) | Trois joueurs, mort et menu à la main : pas essayés |
| Sac commun : même coffre ouvert par deux joueurs séparés | A, E assisté (2 instances) | [relevé](evidence/2026-12-29_rc4.1.md) | Un coffre ; Korogu, emblème, cœur et endurance : tests automatiques seulement |
| Récompense en cours pendant un plantage, sauvegarde après une récompense | A, E assisté (sauvegarde demandée par commande) | [relevé](evidence/2026-12-29_rc4.1.md) | Plantage pendant le ramassage : pas essayé en jeu |
| Fin de Cinétis sur un engrenage | A | [relevé](evidence/2026-12-29_rc4.1.md) | Pas essayé en jeu |

## RC 4.2

| Fonction | Niveau | Preuve et portée |
|---|---|---|
| Compatibilité du protocole 251 et refus des anciens protocoles | A | Suite réseau et test de connexion locale. |
| Ping partagé et retiré par son identifiant | E, partiel | [Relevé des deux sessions](evidence/2026-12-30_rc4.2.md). Sélection et suppression par commande assistée. Dialogue natif au curseur à vérifier. |
| Observation de l'indicateur de sauvegarde natif | A | Le test couvre la journalisation. L'icône permanente reste à reproduire. |
| Rubis posés à drapeau persistant et solde personnel | A | Valeurs natives et idempotence. Ramassage des différentes sources à jouer sur deux PC. |
| Notification native du butin et HUD des équipements en attente | C | Doublons visuels, quantité, son et accès aux détails avec manette à vérifier en jeu. |
| Plaque de sanctuaire avec accesseur physique absent et écho de pression | A | Reproduction synthétique de l'accesseur nul du sanctuaire 040 et du retour de plaque du 033. |
| Scènes des poules et tutoriel de Cocorico locaux | A | Routage et exclusion des drapeaux individuels. Scénarios complets à refaire en jeu. |
| Rattrapage de la mort d'un ennemi campé | A | Mort reçue sans coup récent, filtrage par identifiant et nom, doublon ignoré. Lune de sang à vérifier. |
| Voyageur repris à proximité après renouvellement | C | [Relevé](evidence/2026-12-30_rc4.2.md). Variantes de voyageurs et dialogues à jouer. |
| Manette doublée dans le menu du mod | C | Les menus natifs et les fréquences multiples restent à tester. |
| Gardiens, envol de coffre, plateformes, barrières résolues, chevaux nommés et effets audiovisuels | — | [Relevé](evidence/2026-12-30_rc4.2.md). Les limitations de chaque cas restent ouvertes. |
| Nouvelle partie de plusieurs heures entre deux foyers | — | [Parcours](PROTOCOLE_DEUX_FOYERS.md). Les deux parties réelles analysées utilisaient la RC 4.1. |

## RC 4.3

Tout est détaillé dans [le relevé](evidence/2026-12-31_rc4.3.md) : deux ou trois vrais jeux sur un PC, pilotés par des commandes.

| Fonction | Niveau | Preuve et portée |
|---|---|---|
| Protocole 252, refus des versions précédentes | A | Suite réseau. |
| Rubis d'ennemi et de coffre pour chacun | E, partiel | À deux, à 5 km, après rechargement, mort et gel. Vente et achat non joués. |
| Gardien mobile : vie, pattes, mort, tir | E | À deux et à trois, en Expert. Volants et tourelles non rejoués. |
| Entraînement de Cocorico personnel | E, partiel | Ascenseur, Gardien et grille. Esquives et parades non jouées. |
| Barrière pour qui arrive après | E | Sanctuaire 033. |
| Ballons et coffres | E | Défaut reproduit puis corrigé. |
| Cheval d'un ami sur la carte | E, partiel | Écurie, mort et départ non joués. |
| Voyageurs, poules, ralenti, ping, emblème Expert | E | Ping non essayé après une reconnexion. |
| Rappel des équipements en attente | C | À voir en jeu. |
| Partie entre deux foyers | — | [Parcours](PROTOCOLE_DEUX_FOYERS.md). |

## RC 4.4

Corrections de l'audit, détaillées dans [le relevé](evidence/2026-12-31_rc4.4.md). Vrais jeux sur un PC, pilotés par des commandes ; la mauvaise ligne est simulée.

| Fonction | Niveau | Preuve et portée |
|---|---|---|
| File d'un joueur muet gardée à son retour | A | Le test échoue sans la correction. |
| Registre du butin écrit avant la sauvegarde | A, E partiel | État d'un plantage reproduit sur le disque, registre sans objet dû. |
| Morts partagées après une Lune de sang | E | À deux, 100 ms et 5 % de pertes. |
| Corps physiques sans mouvement protégés | C | Le plantage d'origine n'a jamais été reproduit. |
| Sauvegarde de l'hôte pour tous | E, partiel | À deux : sauvegarde et rechargement. Pas pendant un retour de sac. |
| Endurance | S, E | Trois jeux, 27 min, coupures et pertes simulées, un jeu tué et relancé. |
| Objets relâchés, arbre recoupé, octoroks volants, personnages | C | À voir en jeu. |
| Journaux rangés et export | A | Lanceur. |
| Partie entre deux foyers | — | [Parcours](PROTOCOLE_DEUX_FOYERS.md). |
