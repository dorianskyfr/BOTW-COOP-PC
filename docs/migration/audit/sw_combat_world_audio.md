# Audit (lecture seule) — Savage Wind Co-op 0.6.9.5 : combat, monde partagé, audio, dialogues, cinématiques

Source : sous-agent natif (Explore/Sonnet), le 2026-12-20, sur le commit f3823dd. Les chemins sont relatifs à `runtime/coop/`. Rien n'a été exécuté.

## Ennemis
- **Propriétaire unique par ennemi**, désigné par l'hôte (`enemy_owner`, `enemies.inc:3646`).
  - Par défaut, l'ennemi est géré par le joueur le plus proche, avec une marge de 6 m et au plus un changement toutes les 3 s.
  - Règles de bascule : ALERTSWAP, FIGHTSWAP, LOSTSWAP, CAMPMATES, et BATTLE_HOLD à moins de 40 m.
  - L'hôte reprend l'ennemi si l'invité ne répond plus pendant plus d'une seconde. LOADHOLD le garde chez l'hôte pendant un rechargement.
- **PV** : `life = départ − dégâts locaux − dégâts du partenaire`, écrit directement en mémoire à `+0x848`.
  - KILLPASS amène la vie à 0 chez tous les joueurs.
  - FARDEATH envoie le drapeau de mort à n'importe quelle distance.
  - Chaque jeu exécute sa propre mort et tire son propre butin. Le dernier coup n'est attribué à aucun joueur.
- **Butin** : chacun a le sien par défaut. ONEWORLD (expérimental, deux joueurs) le partage. Les armes d'ennemi ne synchronisent que l'arme en main et le bouclier.
- **Ennemis supplémentaires** : de 0 à 3 copies des ennemis communs. Leurs PV augmentent d'un pourcentage par joueur. Les dégâts ne sont pas ajustés.
- **Joueur à terre** : l'hôte choisit entre Game Over, une réanimation sous 30 s (maintenir A 1,5 s à moins de 2,5 m, retour à 3 cœurs) ou un destin partagé (`A_SET_LIFE(0)`).
- **Boss** : ce sont des ennemis partagés ordinaires, avec un rayon plus grand (Bête 700 m, Ganon 250 m, Fléaux 250 m).
  - Château : les entrées de salle sont partagées, mais les cinématiques intérieures restent propres à chaque joueur. GameClear et IsGanonLiving aussi.
  - Fléau d'une créature divine : `Appear_PGanon*` lance le Demo044_0 du partenaire, avec un rattrapage pour un joueur arrivé tard.

## Monde partagé
Chaque élément a son propre propriétaire. Il n'y a pas de règle commune.

| Élément | Qui fait foi / comportement |
|---|---|
| Objets physiques | Le dernier qui les a bougés, à 20 Hz via `setTransform`/`setLinearVelocity`. |
| Objets portés | Celui qui les porte. |
| Plaques au sol | Les pressions faites chez l'autre sont rejouées. |
| Ascenseurs sur rail | L'hôte. |
| Roues à eau | Celui qui les déclenche. La phase des minuteurs vient de l'hôte. |
| Portes | Copie visuelle seulement. |
| Objets cassables | Cassés aussi chez le partenaire, avec son propre butin. |
| Arbres | Abattus en direct seulement. Ils repoussent au rechargement. |
| Feux | Partagés à toute distance. |
| Coffres et objets ramassés | Par drapeau, dans un rayon de 40 m. |
| Objets au sol | Partagés. |
| Heure, météo, lune de sang, foudre | L'hôte. |
| Animaux placés | Un propriétaire unique, comme les ennemis. |
| Petite faune | L'hôte. |
| Animaux apparus en cours de partie, chevaux sauvages | Non partagés. |

## Audio du partenaire
- **Synchronisés** : pas (rayon de 40 m), coups d'épée, voix, électrocution, gel.
- **Ajoutés en 0.6.3** : arc, bouclier, paravoile, escalade, ramassage, bombes, Magnétisme, repas. Vérifiés seulement dans le journal des sons, pas à l'écoute.
- **Pouvoirs des Prodiges** : effet et son ponctuel, son non vérifié.
- **Runes** : Stasis n'a qu'un effet visuel. Cryonis : non vérifié.

## Dialogues et cinématiques
- **Dialogues** : rien n'est transmis. Choix, boutiques et quêtes restent propres à chaque joueur. Seules la position et l'animation des PNJ sont partagées.
- **Cinématiques** :
  - EV_STORY lance la cinématique chez un partenaire de la même zone à moins de 50 m (400 m pour l'entrée d'une créature) via `callEvent`.
  - STORYWAIT attend l'accusé de réception du partenaire, 120 s au plus.
  - EVCALM cache les avatars pendant la scène.
  - Certaines scènes restent personnelles : Demo000-008, 033, 034, 707, etc.
  - Passer une cinématique n'est pas synchronisé (non vérifié).

## Appels natifs et écritures mémoire
- **Appels natifs** (`guest_call`) : `A_EVT_CALL` 0x700110d590, `A_RB_SET_TRANSFORM`, `A_TREE_FELL`, `A_SET_LIFE`, `A_LIGHTNING_SHOCK_REQUEST`, `A_CREATE_WEAPON`, `A_EQUIP_WEAPON`, `A_GDT_SET_BOOL`, `A_POUCH_ADD`, `A_BLOODMOON_REQUEST`, `A_PLAY_AS`.
- **Écritures directes** : vie (+0x848), bit d'IA (+0x518), position et rotation (+0x1a0/+0x1d0), coup reçu par le joueur, heure.
- **Adresses** : ce sont celles de l'exécutable Switch 1.9.0 (0x7000…), la même version que notre mod exlaunch. Nos adresses et décalages sont donc directement comparables.

## Manques
1. **Monde partagé** : pas de règle d'autorité commune. Butin, coffres et objets cassables restent propres à chaque joueur (ONEWORLD est expérimental et limité à deux joueurs). Les portes sont seulement visuelles, les arbres repoussent, et la faune apparue en cours de partie n'est pas partagée.
2. **Boss** : la mort et les cinématiques restent propres à chaque joueur, et un joueur absent peut manquer la mort. Réceptacle et pouvoir des Prodiges : non gérés.
3. **Dialogues suivis par le partenaire** : absents, c'est un développement entièrement neuf.
4. **Cinématiques** : seule une partie est partagée, le passage n'est pas synchronisé et l'attente est limitée à 120 s.
5. **Audio** : pouvoirs des Prodiges et runes non confirmés, et rien n'a été vérifié à l'écoute.
