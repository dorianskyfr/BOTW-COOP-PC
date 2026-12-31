# Qui décide de quoi

Chaque joueur fait tourner son propre jeu. Pour chaque chose du monde, un seul jeu décide et les autres suivent. Cette table vient de la lecture du code (29 décembre 2026) ; ce n'est pas une liste d'essais. Les essais sont dans la [matrice](MATRICE_VALIDATION.md). Ce que chacun reçoit selon le mode est dans [Ce que chacun reçoit](INTERACTIONS.md).

## Le monde

| Chose | Qui décide | Quand cela change | Code (`runtime/coop/`) |
|---|---|---|---|
| Notre personnage | Nous. Les autres affichent une copie | Jamais | `horse.inc`, `pvp.inc` |
| Ennemis | Un seul jeu les fait bouger, l'hôte au départ. L'hôte le confie au joueur le plus proche ou qui frappe | Joueur plus proche de 6 m, au plus toutes les 3 s. Sans nouvelles pendant 1 s, ou en menu : un autre joueur reprend | `enemies.inc` |
| Vie des ennemis | Chaque jeu compte les coups de son joueur, la vie est calculée avec le total | Un coup n'est jamais compté deux fois | `enemies.inc` |
| Pattes d'un Gardien, hélices d'un Gardien volant | Le jeu du joueur qui frappe ; chaque dégât compte une fois | Un Gardien rechargé reprend l'état des autres | `seamless_guardlegs.inc` |
| Mort d'un ennemi | Le jeu où il tombe la dit à tous. Après une Lune de sang ou un rechargement, une nouvelle mort est redite ; une vieille sauvegarde ne le tue pas une deuxième fois | — | `enemies_frame.inc` |
| Noyade d'un ennemi | Le jeu qui le fait bouger, jamais une copie | Avec l'ennemi | `seamless_foekeep.inc` |
| Réserve de vie des ennemis en mode Expert | Le jeu qui fait bouger l'ennemi ; les coups des autres la vident aussi | Avec l'ennemi, répétée chaque seconde | `seamless_pool.inc` |
| Fléaux, Ganon, Bête | Un seul jeu pour tout le combat | Seulement s'il ne répond plus depuis 5 s ; la vie du boss est gardée | `enemies.inc` (BOSSLOCK) |
| Petits animaux créés par le jeu (insectes, oiseaux, poissons) | Chacun les siens | Jamais (`SAVAGEWIND_COOP_FAUNALOCAL=0` : ceux de l'hôte) | `fauna.inc`, `wildlife.inc` |
| Petits animaux posés par la carte | Le premier qui attrape ; il disparaît chez les autres | — | `critters.inc` |
| Gibier | Comme les ennemis | Comme les ennemis | `enemies.inc` |
| Chevaux, moto | Le cavalier | Après la descente, suivi 120 s au plus à moins de 150 m | `horse.inc`, `cyclefx.inc` |
| Orbes de Ruta (assaut) | Celui qui tire ; éteinte chez l’un, éteinte chez tous | À chaque changement, puis chaque seconde | `seamless_orbs.inc` |
| Épreuve de la Tétralame Mort-Subite | Chacun la sienne ; camps, sanctuaires et fin communs. La fin d'un partenaire attend que la nôtre soit finie ou quittée | — | `seamless_onehit.inc` |
| Épée de légende et Épreuve de l'épée | Chacun retire la sienne avec ses cœurs, et mène sa propre épreuve | Jamais | `story.inc`, `../coop_swordscene.h` |
| Essai d'une course ou d'une épreuve | Chacun le sien ; seul un essai gagné est partagé | — | `seamless_attempts.inc` |
| Personnages non joueurs | Le joueur le plus proche ; de très près, chacun a le sien ; Sidon, Riju et Teba au combat : toujours chacun le sien | 20 m plus près, au plus toutes les 10 s | `npc.inc` |
| Objets déplacés (Polaris, stase, caisses, boules) | Celui qui les tient ou les pousse | Sans nouvelles pendant 1,5 s, l'objet est libre. Deux joueurs ensemble : le dernier qui agit, puis le plus petit numéro | `objects.inc`, `../coop_net.c` |
| Objet bloqué par Cinetis | Celui qui a lancé Cinetis ; les coups des autres s'ajoutent. Deux à la fois : le plus petit numéro | Jusqu'à la fin du vol | `seamless_stasis.inc` |
| Bloc Cryonis | Celui qui l'a créé ; un autre peut le briser en le visant | Jamais | `runes.inc` |
| Feux et marmites | Le dernier qui allume ou éteint ; retenu 15 min | Après une coupure, le changement le plus récent gagne | `fire.inc`, `seamless_firestate.h` |
| Marqueurs de carte | Celui qui les pose ; chacun peut les enlever | Après une coupure, le changement le plus récent gagne | `mapmark.inc`, `seamless_marks.inc` |
| Ping temporaire de la tablette | Celui qui le pose ; chaque joueur peut le supprimer depuis la carte | La suppression s'applique à l'identifiant du ping et est gardée pendant sa durée de vie dans la session | `ping.inc` |
| Engrenages, balançoires des sanctuaires | Chaque jeu fait tourner les siens ; pendant une Cinétis, celui qui l'a lancée | La fin de la Cinétis est dite aussitôt (`STASISEND`) | `objects.inc`, `seamless_stasis.inc` |
| Boulets que le jeu fait tomber | Chaque jeu les siens : ils peuvent rouler à deux endroits | — | `objects.inc` |
| Interrupteurs, torches | Tous : les appuis s'ajoutent | Relâché après 5 s sans nouvelles | `switches.inc` |
| Entraînement de combat de Cocorico | Le joueur effectue ses propres gestes et déclenche ses consignes | Aucun changement d'autorité sur son Gardien d'entraînement | `story.inc`, `enemies.inc`, `gate.inc` |
| Attaque de poules | Le jeu du joueur qui déclenche la scène | La scène ne se lance que dans ce jeu | `story.inc` |
| Plateformes et minuteries | L'hôte, sauf si un joueur les a déclenchées | Sans nouvelles de l'hôte pendant 5 s, chaque jeu reprend les siennes | `water.inc`, `beast.inc` |
| Décor cassé, ennemis déjà morts | Celui qui casse ou tue ; les autres rattrapent | La Lune de sang remet à neuf | `gone.inc` |
| Projectiles d'un ennemi | Le jeu qui fait bouger cet ennemi | Avec lui | `shots.inc` |
| Coups entre joueurs | Le jeu de la victime ; pour une flèche, celui du tireur. L'hôte peut tout couper | Jamais | `pvp.inc`, `arrows.inc` |
| Heure, Lune de sang | L'hôte | Un invité en retard est remis à l'heure ; une Lune manquée est rejouée une fois | `world.inc` |
| Météo | L'hôte, pour les joueurs qui sont dans le même climat que lui ; ailleurs, le jeu de chacun | En changeant de région | `weather.inc`, `seamless_sky.h` |
| Dragons | Celui dont le dragon vole depuis le plus longtemps ; les autres se calent sur le même endroit de la même route | Quand son dragon disparaît, un autre jeu prend la suite | `dragon.inc`, `seamless_dragon.h` |
| Sac commun après une place perdue | Chacun rejoue à l’absent ses propres changements, dans l’ordre | Avant toute comparaison des comptes. Trop de changements manqués : les comptes sont comparés comme avant | `seamless_baglog.inc`, `seamless_baglog.h` |
| Passages ouverts, lanternes bleues | Celui qui ouvre ou allume ; gardé dans l'aventure | Jamais refermés | `seamless_passage.inc` |
| Yeux de malice | Celui qui détruit l'œil | Reviennent à la Lune de sang, comme dans le jeu | `seamless_passage.inc` |

## La progression et les récompenses

| Chose | Qui décide | Joueur absent | Code |
|---|---|---|---|
| Dialogue important | Tous les joueurs proches disent oui | Sans réponse, l'invitation se ferme après 45 s | `seamless_talk.inc` |
| Scène | Celui qui la lance ; jouée aussi par qui est à moins de 50 m et libre | Pas de téléportation | `story.inc` |
| Étape de quête | Celui qui la fait ; elle vaut pour tous | Rattrapée à la connexion, une seule fois, avec sa récompense | `seamless_progress.inc` |
| Cœur et pouvoir d'une Créature divine | Chaque jeu donne les siens | Donnés à la connexion | `seamless_rewards.inc` |
| Tours | Celui qui active la tour ; elle vaut pour tous | Rattrapées à la connexion | `gate.inc`, `seamless_progress.inc` |
| Sanctuaires terminés | Celui qui réussit ; un emblème chacun, voyage et carte ouverts pour tous | Rattrapés à la connexion, à toute distance. En coopération libre, chacun les siens | `gate.inc`, `seamless_progress.inc` |
| Appareil photo, tablette, fourneaux antiques, moto | Celui qui débloque ; cela vaut pour tous (les photos et le compendium restent à chacun) | Rattrapés à la connexion | `world.inc`, `seamless_progress.inc` |
| Statue maléfique (échange de cœurs et d'endurance) | Chacun la sienne | Sans objet | `../coop_ownflags.h` |
| Grandes Fées, fin de l'Épreuve de l'épée | Chacun les siennes : elles vont avec un nombre propre au joueur | Sans objet | `../coop_ownflags.h` |
| Coffre, Korogu | Le premier qui l'ouvre ou le trouve ; chacun reçoit sa part à toute distance | Rattrapés à la connexion | `gate.inc`, `seamless_shares.inc`, `seamless_progress.inc` |
| Rubis posé par la carte, avec drapeau de ramassage | Le jeu qui confirme le ramassage ; chaque portefeuille reçoit la valeur de ce rubis une fois | Rattrapé avec le drapeau par le journal d'aventure | `gate.inc`, `seamless_progress.inc`, `seamless_worldflag.h` |
| Butin d'un ennemi (classique) | Le premier qui prend l'objet ; les autres reçoivent le même, une fois | Rattrapé au retour, selon ce que contient sa sauvegarde | `seamless_loot.inc` |
| Pages d'une scène vue ensemble | Tous : la page tourne quand chacun a validé | Pas attendu ; 45 s au plus pour un joueur qui ne répond pas | `seamless_pages.inc` |
| Objet au sol | Premier arrivé ; à égalité, le plus petit numéro | Sans objet | `drops.inc`, `seamless_race.h` |
| Sac et rubis partagés (options de l'hôte) | Chacun envoie ses gains et ses dépenses. Celui qui revient d'une vieille sauvegarde prend le sac du groupe | Le sac du groupe | `sharedinv.inc`, `seamless_onepouch.inc` |
| Repos | Vote de tous, ou l'hôte seul | 15 s pour voter | `rest.inc` |
| Sauvegarde | Chacun la sienne, sauf si l'hôte sauvegarde pour tous | L'invité peut de nouveau sauvegarder 10 s après la perte de l'hôte | `hostsave.inc` |
| Règles de la partie | L'hôte | Reçues à la connexion | `../coop_net.c` |

## Si quelqu'un part

- **Un invité** : ses ennemis et objets passent à un autre joueur. Sa place reste réservée, et ce qu'il a manqué l'attend ; si la salle est pleine, elle est rendue après 30 s et il revient avec un rattrapage complet.
- **L'hôte** : la partie s'arrête d'être commune. **Aucun invité ne devient hôte.** Chacun continue seul dans son monde, sans rien perdre, et la partie reprend quand l'hôte relance la sienne.

Pourquoi pas de changement d'hôte : l'heure, les règles, l'arbitrage des ennemis et le relais entre invités passent par lui. Le remplacer en cours de jeu demanderait un nouveau protocole. Ce n'est pas prévu pour la 1.0.
