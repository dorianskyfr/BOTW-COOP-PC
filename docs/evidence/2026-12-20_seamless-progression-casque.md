# Progression collective (G1–G3) — essais du 20 décembre 2026

Module : `runtime/coop/seamless_progress.inc`, avec `seamless_journal.h` (logique pure) et `seamless_steps.inc` (13 étapes de Rudania, Medoh et Naboris, portées du projet Switch). Protocole du fork : 241.

## Niveaux atteints
- **C** : compilation complète (`Co-op/build_coop.sh`), aucun avertissement avec `-Wall`.
- **A** : `tools/seamless/run_tests.ps1` → 30 tests réussis sur 30.
  - Les 20 modes de `test_coop_net` passent en protocole 241.
  - Les 9 tests ciblés upstream passent. `test_coop_share_idempotency` a reçu des fonctions vides pour les nouveaux points d'appel.
  - `test_seamless_progress` couvre :
    - le journal sans doublon et son format ;
    - l'ordre des prérequis, la table des étapes et les boucles refusées ;
    - l'exemple du casque à 4 joueurs simulés, dont un sans la quête ;
    - la reconnaissance d'une même partie.
- **E** : essais en jeu assistés, détaillés ci-dessous. Deux instances tournent en boucle locale sur ce PC.

## Méthode des essais en jeu
- Programme : `build/coop-dist/Co-op/savagewind.exe` (ce dépôt), lancé par `tools/seamless/run_multi.ps1`.
- Outils de pilotage, documentés comme l'exige le projet :
  - `SAVAGEWIND_INPUT` : trois appuis sur A pour charger la partie.
  - Aucune téléportation de test (`-Warp ""`).
  - Aucun drapeau, aucune vie ni aucun objet n'est forcé avec les outils de développement.
- Sauvegardes : de vraies sauvegardes de la partie coop Switch de Dorian (même exécutable 1.9.0, même format de 1 027 248 octets), copiées dans chaque instance. Les originaux ne sont pas touchés.
  - `nab2-riju/j2_coop1.sav` : J2 vient d'accepter la quête de Riju.
  - `nab11-casque/j1_coop3.sav` : J1 vient de battre Kohga **à la main** (Dorian, manette) et d'ouvrir le coffre du casque.
  - `nab13-j2-remise/j2_coop0.sav` : J2 a remis le casque à Riju **à la main** sur Switch.
- Ce sont deux instances sur un seul PC, sans joueur humain pendant l'essai. Les actions de jeu (combat contre Kohga, remise à Riju) ont été jouées à la main sur Switch. L'essai natif vérifie ce que le moteur fait de ces états.

## Exemple obligatoire du cahier des charges

| # | Étape | Résultat natif | Preuve (journal du jeu) |
|---|---|---|---|
| 1 | J1 bat Kohga | Joué à la main sur Switch (nab11) | |
| 2 | J1 récupère le casque | État de nab11 : casque dans l'inventaire de J1 | `nab-helm1/p0` : « step Naboris: Thunder Helm recovered done here: journal, sent to the partners » |
| 3 | J2 reçoit la progression | ✅ | `nab-helm1/p1` : « step Naboris: Thunder Helm recovered applied (player 0): 7 flags set, 0 cleared ». Le jeu de J2 fait ensuite avancer seul sa quête (`RemainsElectric_2nd`). |
| 4 | J2 rend le casque à Riju | Joué à la main sur Switch (nab13). Pas encore rejoué dans le jeu natif | |
| 5 | Le casque disparaît chez J1 | ✅ | `nab-helm2/p0` : « step Naboris: helm handed to Riju applied (player 1): 5 flags set, 1 cleared, handed item taken from our pouch: Obj_Armor_115_Head » ; le module de dépôts confirme « Obj_Armor_115_Head x1 left our pouch (1 -> 0) » |
| 6 | L'équipe poursuit la quête | ✅ pour la propagation | Les deux jeux sont à l'étape « remis à Riju ». L'assaut extérieur (étape suivante) n'a pas été rejoué en natif |
| 7a | Rechargement | ✅ | `nab-helm2` relancé avec J1 seul, sur l'ancienne sauvegarde nab11 et le journal conservé : « loaded save: 1 journal steps missing here: set again », « helm handed to Riju restored … handed item taken from our pouch », « Obj_Armor_115_Head x1 left our pouch (1 -> 0) » |
| 7b | Reconnexion | ✅ après correctif | `nab-helm3` : J2 est arrêté à 110 s et relancé à 131 s, sur une sauvegarde sans l'étape. On obtient « loaded save: 2 journal steps missing here: set again », « Thunder Helm recovered restored (player 0): 7 flags set », puis « restored RemainsElectric_2nd ». L'hôte voit « player 2 (new session): our journal of 6 entries goes to them » |

## Défaut trouvé et corrigé pendant l'essai
- Lors de la première reconnexion (`nab-helm3`, premier passage), un drapeau de quête rattrapé (`RemainsElectric_2nd`) a fait poser par le jeu lui-même le déclencheur `Electric_Relic_GetBack`. Les 7 autres drapeaux de l'étape n'ont jamais été posés : le journal disait « fait » et le contrôle de rechargement passait après le rattrapage.
- Correctifs :
  1. Rien de reçu n'est appliqué tant que le contrôle de rechargement n'a pas eu lieu pour le chargement courant.
  2. Une étape inscrite au journal mais dont le déclencheur est absent du jeu est réécrite en entier.
  3. Un rétablissement reste un rétablissement s'il est fusionné avec une entrée reçue.
- Deuxième passage : correct (ligne 7b).

## Limites connues
- La reconnaissance d'une même partie repose sur une heuristique : au moins la moitié des entrées les plus anciennes du journal sont présentes dans la sauvegarde. Une nouvelle partie déjà bien avancée dans le même profil pourrait passer ce test. Le journal est rangé à part quand le test échoue. Un identifiant de partie conservé dans la sauvegarde reste à faire.
- Le journal est propre à chaque dossier de données (profil). Les modes Normal et Expert ne sont pas encore séparés.
- Seules 13 étapes collectives sont décrites (Rudania, Medoh, Naboris jusqu'à l'assaut). Les autres quêtes passent par le journal des drapeaux de quête (`far_quest`), avec leurs objets, mais sans les écritures multiples d'une étape.
- Pas d'essai à 3 joueurs ou plus en jeu, pas d'essai en LAN ni sur plusieurs PC (réservés à Dorian).
