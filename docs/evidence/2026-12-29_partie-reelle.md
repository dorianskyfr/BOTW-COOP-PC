# 2026-12-29 — corrections après la partie réelle du 28 décembre

Point de départ : une vraie partie de l'hôte et d'un ami, chacun chez soi, le 28 décembre 2026 (rc.2, mode Expert, Plateau du Prélude). Puis deux demandes : progression commune à toute distance, et journal de diagnostic.

## Ce qui a servi de preuve

- **Journaux de l'hôte** : lus en entier. **Journaux de l'invité : demandés, pas reçus, donc pas lus.** Ce qui se passait sur son écran est déduit de ce que l'hôte a reçu, puis reproduit avec deux jeux.
- **Essais en jeu** (s160 à s196) : deux ou trois vrais jeux sur **un seul PC**, avec des copies de sauvegardes. Des commandes de pilotage déplacent Link, blessent des ennemis, allument un feu ou lancent la Lune de sang. Ce ne sont pas des parties naturelles.
- **Ligne lente simulée** quand c'est écrit : 60 ms de délai, 15 ms de gigue, 1 % de pertes, et des coupures totales de 20 à 45 s. Ce n'est pas internet.
- **Pas encore fait** : cette version entre deux maisons.

## Bug par bug

| Bug signalé | Dans les journaux de l'hôte | Cause | Correction (interrupteur) | Fichiers (`runtime/coop/`) | Essais | Résultat | Limites |
|---|---|---|---|---|---|---|---|
| Marqueurs de carte absents | Marqueur envoyé une seule fois, jamais redit après une mort | Un rechargement ramenait l'ancienne carte ; une épingle de la même couleur était refusée | Liste de la session, redite au retour ; autre couleur si la nôtre est prise ; le plus récent gagne (`MARKSYNC`) | `seamless_marks.*`, `mapmark.inc` | A, 2 jeux, mort, coupure | Cartes identiques | 96 marqueurs par session |
| Butin d'ennemi pour un seul joueur | Butin tiré et ramassé seulement par qui est sur place | Aucun partage en mode classique | Registre commun : le premier qui prend, chacun reçoit, une fois (`LOOTSHARE`) | `seamless_loot.*` | A, 2 et 3 jeux, ligne lente, joueur à 120 m, prise simultanée, sac plein, arrêt brutal, Lune de sang | Une fois chacun | Rubis et cœurs : chacun les siens. Ennemis sans numéro de carte (créés par une scène) : pas partagés |
| Ennemis sous le sol ou invisibles | Vitesse de chute de 289 au changement de joueur | La copie gardait la vitesse accumulée et traversait le sol | Vitesse remise à zéro ; ennemi remis sur son sol, trois fois au plus (`FOEGROUND`) | `seamless_foeground.*` | A, 2 jeux | Plus vu | Le cas exact de la partie n'a pas été rejoué à l'identique |
| Ennemis tués qui reviennent | « 3 of 7 enemy flags were off here, set again » 2 à 6 s après chacune des 14 morts de l'hôte | Les morts étaient remises après la création du monde | Remises pendant le chargement (`EARLYKILLS`) | `seamless_reloadkeep.inc` | A, 2 et 3 jeux, morts Expert, Lune de sang | Restent morts ; reviennent à la Lune de sang | — |
| Tonneaux et bombes | Tonneaux à 22–28 m : « an unload, not sent » | Une explosion en chaîne prise pour un déchargement | Explosion reconnue et envoyée (`BLASTGONE`) | `seamless_blast.h`, `objects.inc` | A, 2 jeux ; bombes ronde et carrée tenues, lancées, explosées | Identique chez les deux ; 0,8 m d'écart au plus pendant que la bombe roule | — |
| Dialogues et scènes décalés | Première tour : l'un lit, l'autre non | Chaque jeu tournait ses pages | Une page tourne quand tous ont validé, 45 s au plus (`PAGESYNC`) | `seamless_pages.inc`, `../coop_pages.h` | A, 2 jeux, scène de la tour | Pages ensemble | Toutes les scènes n'ont pas été jouées |
| Plateformes flottantes, radeaux | Coffre flottant : 9 changements de main en 90 s | L'eau bouge les deux copies, prise pour un geste du joueur ; la copie avançait sans vitesse et laissait Link derrière | L'eau ne donne plus l'objet ; la copie avance avec sa vitesse (`RIDEFOLLOW`) | `seamless_ride.h`, `objects.inc` | A, 2 jeux : radeau 60 m à deux dessus, plaque Polaris avec l'invité dessus | Les deux joueurs restent à bord | Invité qui souffle avec la feuille Korogu : pas essayé |
| Retour après une mort | Link marche 2 à 4 s, puis saute près de l'ami | Le déplacement venait après l'image | Écran noir jusqu'à la bonne place ; une fois l'image visible, plus de déplacement (`RESPAWNFADE`) | `seamless_respawn.*`, `gate.inc` | A, 2 jeux, ami proche, loin, absent | Une seule arrivée | — |
| Marmites et feux | Feu dit une seule fois | Après un chargement, le jeu les recrée éteints | Feux gardés 15 min pour la session ; le plus récent gagne (`FIRESTATE`) | `seamless_firestate.h`, `fire.inc` | A, 2 jeux, mort, coupure | Même état | Un feu de bois posé par un joueur part avec le chargement |
| Plats perdus après une mort | « 0 dishes back, 1 eaten since the save taken », deux fois | Le mod retirait, deux secondes après le retour, les plats mangés depuis la sauvegarde. Le jeu seul ne le fait pas | Ce qui a été mangé revient avec les cœurs de la sauvegarde ; ce qui a été donné, vendu ou jeté reste parti (`EATBACK`) | `../coop_eatback.h`, `seamless_deathbag.inc` | A, 2 jeux, noyade | Plats gardés | — |
| Bloc Cryonis de l'ami indestructible | Copie sans réaction | L'esprit du bloc copié est coupé pour qu'il ne casse pas seul | Réveillé quand on le vise (`ICEBREAKER`) | `seamless_iceaim.h`, `runes.inc` | A, 2 jeux : visé, visé ailleurs, sous les pieds | Se brise chez les deux | Polaris et bombes ne le brisent pas, comme avant |
| Bâtons et objets posés | Lance à 0,63–0,73 m des mains, menu ouvert : prise pour un objet jeté | La pose du menu écarte l'arme | Partagée seulement quand le sac l'a lâchée (`HELDMENU`) | `seamless_menudrop.h`, `drops.inc` | A, 2 jeux, baguette de feu posée puis prise | Un seul exemplaire | — |
| Cinetis | Coups de l'invité sans effet | L'élan ne partait que chez l'invité | L'élan est transmis à celui qui tient l'objet (`STASISPUSH`) | `seamless_stasis.inc` | A, 2 jeux, dans les deux sens | L'objet part chez les deux | Un seul sanctuaire essayé |

## Progression à toute distance (mode Seamless par défaut)

| Situation | Essai | Résultat |
|---|---|---|
| Sanctuaire fini à 2 140 m de l'ami, ami absent, sanctuaire du DLC | 2 jeux | Fini, ouvert au voyage et placé sur la carte ; un emblème chacun |
| Coffre à 644 m, Korogu à 390 m | 2 jeux | Contenu ou noix pour chacun |
| Butin d'ennemi, joueur à 120 m | 3 jeux, ligne lente | Chacun le sien |
| Sac plein | 2 jeux | L'objet attend et arrive quand il y a de la place |
| Prise au même instant | 3 jeux, ligne lente | Un chacun |
| Jeu tué brutalement, vieille sauvegarde | 3 jeux, ligne lente | Reçoit ce qui manque, rien en double |
| Sauvegarde remplacée par une autre | 2 jeux | Rien n'est donné deux fois ; le butin suivant arrive |
| Arme lancée | 2 jeux | Reste unique |
| Survie coopérative | 2 jeux | Un seul butin, au premier |
| Épreuve de force et sanctuaire caché : le combat ou l'énigme eux-mêmes | — | **Pas essayé** cette fois ; ils utilisent les mêmes règles de partage |
| Mort pendant qu'une récompense attend, fagot de flèches partagé | — | **Pas essayé en jeu** ; couvert par les tests automatiques du registre |
| Relais relancé pendant une distribution | — | **Pas essayé en jeu** |

## Autres anomalies trouvées dans les journaux

- **Boulet de pierre** : 20 fois « moved here: ours ». Chaque jeu fait tomber son propre boulet. Il peut donc rouler à deux endroits différents. **Pas corrigé** ; aucun effet sur la progression.
- **Pertes entre invités** : le chiffre de 51 % venait du calcul. L'hôte ne relaie qu'une partie des paquets. Il n'est plus affiché.
- **File d'envoi, mémoire** : pas de saturation ni de fuite vue dans les journaux de l'hôte.

## Relecture indépendante

Trois relectures par des agents séparés, sans droit de modifier. Tous les défauts retenus sont corrigés, avec un test quand la règle peut être isolée :

- Le registre du butin suit maintenant le contenu exact de la sauvegarde. Avant, une partie chargée en solo puis en coopération pouvait rendre un ancien butin.
- Un registre plein (4 096 prises) n'oublie plus ce qui a été donné.
- Une arme prise à un ennemi encore debout ne bloque plus celle de sa vie suivante.
- Marqueurs et feux : après une coupure, le plus récent gagne.
- Un ami absent au retour ne provoque plus de déplacement une fois l'image visible.
- Cryonis : seul le bloc visé réagit.
- Serveur de diagnostic : un envoi lent ne bloque plus les autres.

Une arme prise par l'un pendant que l'ennemi la tient encore chez l'autre est couverte par le code, **pas essayée en jeu**.

## Journal de diagnostic et envoi

- Journal toujours actif, écrit chaque seconde par un fil séparé. Même numéro de session chez tous. Coupure brutale : pas de ligne `end`. Reconnexion vue en 11,7 s.
- Touche **F4** ou menu Coop, « Signaler un bug » : le moment, la région et les objets proches sont notés.
- Envoi par le launcher **seulement après accord**, compressé, repris plus tard si le serveur est absent. Fermeture en 1,1 s serveur éteint. Deux joueurs regroupés dans une session, sans doublon.
- Coût mesuré à deux jeux sur un PC : 16,67 ms par image avec et sans journal, processeur 15 à 18 % dans les deux cas.
- **Aucun serveur public n'existe** : cette version n'envoie rien tant qu'une adresse n'est pas réglée. L'image Docker n'a jamais été construite ni déployée.

## Répétition avec le paquet final

Deux launchers et deux jeux **sur un seul PC**, avec les fichiers à publier :

- Mise à jour rc.2 vers rc.3 par le launcher, depuis un serveur local : launcher remplacé, mod installé, fichiers vérifiés. L'hôte avait la rc.2 du mod. L'invité avait déjà la rc.3 du mod, réinstallée.
- Un premier essai avait été refusé : Windows tenait encore un fichier du mod, et l'ancienne version avait été remise. Le launcher réessaie maintenant pendant 2 secondes.
- Partie par code : connexion directe, les deux Link dans le monde.
- Jeu et launcher de l'invité arrêtés brutalement : il revient au même endroit, 36 s après avoir relancé.
- Journaux exportés des deux côtés : ni pseudo, ni nom de compte, ni code, ni adresse extérieure.
- Launcher de l'invité relancé alors que son jeu tourne encore : il affiche une erreur de fichier utilisé et ne lance rien. Fermer le jeu, puis relancer. Le message n'est pas clair, **pas corrigé**.

## Tests automatiques

84 programmes de test du jeu, 264 vérifications du launcher et 17 tests du serveur, tous réussis le 29 décembre 2026. Ils ne remplacent pas les essais en jeu ci-dessus.
