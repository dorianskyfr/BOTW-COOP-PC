# Invitations aux combats scénarisés (sprint 7)

Niveau : **C** (compilé), **A** (32/32 tests), **E partiel** (tests en jeu assistés, deux instances locales sur un seul PC,
RTX 3070). Ni LAN, ni VPN, ni plusieurs PC. Pas encore de test à 3 joueurs ou plus.

## Fonctionnement

`runtime/coop/invite.inc` (événement 204, `SAVAGEWIND_COOP_INVITE`, actif par défaut) :

- concerne seulement les boss scénarisés (`shared_boss_name` : Fléaux, Fléaux du château, Ganon, la Bête Ganon).
  Les ennemis ordinaires ne déclenchent jamais d'invitation ;
- chaque combat est identifié par le boss (nom et hash), la zone, l'initiateur (le premier à avoir commencé ; à égalité
  sous 3 s, le plus petit identifiant de joueur), le joueur qui fait tourner le boss, les PV, les participants
  (joueurs à moins de 55 m du boss) et son état (en cours ou terminé) ;
- les messages reçus sont validés : version, opération, nom (jeu de caractères et liste des boss), 2 ≤ PV max ≤ 100 000,
  0 ≤ PV ≤ PV max. Un message ne revient jamais à son émetteur. Un combat sans nouvelles depuis 60 s sort de la liste ;
- bannière non bloquante pendant 15 s, différée pendant une scène :
  « Combat scénarisé : « [joueur] a commencé le combat contre [boss]. » Bas : rejoindre » ;
- trois réponses :
  - **Rejoindre** : maintenir Bas 0,8 s, ou `coop fight join N`. Vérifications locales (combat encore listé et en cours,
    participants présents, pas déjà dans un autre combat, Fléau pas déjà vaincu ici), puis « téléportation vers un
    partenaire » (`tpbuddy.inc`, emplacement sûr choisi par lancer de rayons) ;
  - **Rejoindre plus tard** : la section « Combats en cours » du menu co-op (page du salon) affiche une ligne par
    combat (jusqu'à 4), avec un bouton « Rejoindre ». Elle indique le boss, qui a commencé le combat, les PV et le
    nombre de combattants. La commande `coop fights` donne la même liste ;
  - **Ignorer** : `coop fight ignore N`. La progression et les récompenses de la victoire arrivent quand même.
- aucune téléportation forcée :
  - `story.inc` ne lance pas chez un joueur à plus de 30 m la scène de début de combat d'un partenaire
    (`ClearRemains*`, `PGanonAppear*`) ;
  - `beast.inc` attend, pour démarrer localement le boss d'une Créature divine, qu'un partenaire soit à moins de 30 m.
    Ce partenaire est présent après un « Rejoindre » ou quand le joueur s'approche à pied.
- une demande de téléportation non prise en charge sous 20 s est reprise (`coop_tpbuddy_cancel`). Cela couvre un jeu en
  pause ou une bulle d'aide (événement `Demo049_0`). La téléportation ne part donc jamais longtemps après coup. La
  demande est aussi reprise si le combat se termine entre-temps.

## Tests en jeu (Medoh et Rudania, points Switch `medoh-fleau-arc` et `rdn19-avant-fleau`)

| Run | Scénario | Résultat |
|---|---|---|
| s7-invite1 (Rudania) | 1 : J1 commence, J2 accepte (`coop fight join 1`) | 1er essai refusé par tpbuddy (partenaire pas au sol), 2e : saut de 77 m, « arrivé », J2 suit le boss du joueur 1, participants 0x3 |
| s7-invite2 (Rudania) | 1 : bannière, puis Bas maintenu | texte vérifié par `coop rest status` ; saut de 96 m, « Arrivé : vous participez au combat » ; J1 ne revoit pas l'intro (LATEINTRO) |
| s7-invite3 (Medoh) | 7 : J2 accepte après la mort du boss | refus « Ce combat n'est plus dans la liste », aucune téléportation |
| s7-invite3 (Medoh) | 5 : J2 n'a pas combattu | J2 reçoit `Clear_RemainsWind`, l'âme de Revali (0 → 1), « Wind freed ». Défaut vu : J2 aspiré par la scène de début partagée (corrigé dans story.inc) |
| s7-invite4 (Medoh) | absence de téléportation forcée | J2 à 99 m : « not starting … (invitation instead; 99 m) ». La demande de J2 est restée en attente derrière une bulle d'aide et a fini en « échec » sans être annulée (corrigé, voir s7-invite5) |
| s7-invite5 (Medoh) | demande pendant une bulle d'aide | « join 1 taken back (still not started after 20 s) ». Défaut vu : `beast.inc` a démarré le combat chez J2 à distance et l'a placé dans l'arène (corrigé, voir s7-invite6) |
| s7-invite8 (Medoh) | « Rejoindre » depuis la ligne du menu co-op (`coop menu press fight=1`) | ligne relevée dans le journal : « Contre l'Ombre de vent \| Rejoindre \| Commencé par Test0. PV 800 / 800. 1 au combat… ». Ensuite : saut de 95 m, « Arrivé », démarrage local du boss. Le rendu visuel de la ligne n'a pas été capturé |
| s7-invite9 (Medoh) | 3 : J2 rejoint en phase 2, puis victoire | J1 seul descend le boss à 375/800 (pilote d'arc, scène de phase 2 partagée). J2, à 82 m, n'est pas aspiré. Ensuite `coop fight join 1` : saut de 81 m, « Arrivé », démarrage local du boss. J2 voit son intro, J1 ne la revoit pas. Chez J2 : PV 375/800 (« own 0, theirs 425 »), boss suivi sur celui de J1. J2 termine le combat seul au pilote (375 → 0, 7 touches sur 50 tirs) : coup final unique, scène de mort Demo712_0 / Die démarrée ensemble, combat retiré des deux listes (« ended ») |
| s7-invite6 (Medoh) | absence de téléportation forcée et « Rejoindre plus tard » | J2 à 96 m reste libre (« our own boss start waits: no partner within 30 m »), la bannière expire. Ensuite `coop fight join 1` : saut de 86 m, « Arrivé », démarrage local du boss chez J2 seul (« not sent »). J1 ne revoit pas l'intro |

**Ennemis ordinaires (relevé des journaux des runs s7-\*)** : 43 lignes d'invitation, toutes pour un Fléau
(`Enemy_SiteBoss_Bow` 33, `Enemy_SiteBoss_Lsword` 10). Aucune pour les autres ennemis présents dans les mêmes runs :
`Enemy_Guardian_Mini_Baby_Dark`, `Enemy_Guardian_Mini_Junior_Dark`, `Enemy_GanonGrudge*` et les pièces de boss `_R` et
`_ChildDevice`. Ces ennemis étaient tous dans des Créatures divines. Aucun combat contre un ennemi du monde ouvert
(Bokoblin, Lynel…) n'a été testé.

![J2 arrivé dans le combat (s7-invite6)](2026-12-21_invitation-arrivee-j2.png)

J2 arrivé en phase 2 : son intro locale (s7-invite9), puis Medoh purifiée après son coup final :

![Intro locale de J2 en phase 2](2026-12-21_invitation-phase2-intro-j2.png)
![Victoire après un arrivant tardif](2026-12-21_invitation-phase2-victoire-j2.png)

Bulle d'aide qui retenait la demande de J2 (s7-invite5) :

![Bulle d'aide en pause (s7-invite5)](2026-12-21_invitation-pause-j2.png)

Les captures ne montrent pas l'interface co-op (ImGui). Les textes de bannière ont été relevés avec `coop rest status`.

## Interventions de pilotage

- téléportation de J1 devant l'unité centrale et A pour démarrer le combat ;
- A pour fermer les bulles d'aide ;
- `coop fight join 1` envoyé par le port de contrôle à la place du bouton ;
- s7-invite9 : `give Animal_Insect_F 15` (fées) pour J1 puis pour J2. Téléportation aux postes de tir J1 (0 ; 17,8 ; 4) et
  J2 (10 ; 17,8 ; 10). Pilote `blight_bow.py` (`BLIGHT_BOSS=Enemy_SiteBoss_Bow`, `BLIGHT_ARROW=NormalArrow`, visée
  relevée de 8 m), arrêté chez J1 à 375 PV pour laisser J2 rejoindre en phase 2.

Dans s7-invite6 et s7-invite8, J1 n'était pas piloté pendant le combat et est mort (game over). Son boss a donc disparu de son monde et
le combat est sorti de sa liste. Ce n'est pas un résultat d'invitation.

## Reste à faire

- capture d'écran de la section « Combats en cours » ;
- scénarios 4 et 6 (partir et revenir, reconnexion), 8 à 10 (3 et 4 joueurs, deux combats en
  même temps), vérification qu'un ennemi ordinaire ne déclenche pas d'invitation en jeu ;
- tests LAN, VPN et sur plusieurs PC : réservés à Dorian.
