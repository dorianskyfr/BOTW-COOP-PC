# Rudania : Ombre de feu vaincue et créature libérée sur PC (22 décembre 2026)

Niveau **E, assisté** : deux instances locales sur un PC (run `s9-rudania`), version de travail `efa990e`. Le combat
gagné ici est bien celui de la version PC.

## Résultat

| Étape | J1 | J2 |
|---|---|---|
| Phase 1, 800 → 390 PV | dégâts partagés | dégâts partagés |
| Phase 2 : bombe avalée pendant l'aspiration, bouclier brisé, boss au sol (−9 PV) | vu | vu |
| Mort en plein combat, « Recommencer », retour dans l'arène | boss retrouvé à 81/800 | boss retrouvé à 72/800 |
| Dégâts cumulés | 628 | 172 (dernier coup) |
| Mort du boss | partagée | partagée |
| Réceptacle personnel, 4 → 5 cœurs | oui | oui |
| Unité centrale activée, scène de Daruk, sortie de Rudania | oui, son choix | oui, son choix |
| Bouclier de Daruk reçu | oui | oui |
| Sauvegarde, fermeture, relance | 5 cœurs, pouvoir ×3 | 5 cœurs, pouvoir ×3 |
| Pouvoir utilisé contre l'explosion d'une bombe | ×3 → ×2, aucun cœur perdu | ×3 → ×2, aucun cœur perdu |

Images : [bombes](2026-12-22_ombre-feu-bombe-j1-j2.jpg), [réceptacles](2026-12-22_ombre-feu-receptacles-j1-j2.jpg),
[Daruk](2026-12-22_ombre-feu-daruk-j1-j2.jpg), [pouvoir reçu](2026-12-22_ombre-feu-bouclier-recu-j1-j2.jpg),
[pouvoir utilisé](2026-12-22_ombre-feu-bouclier-utilise-j1-j2.jpg).

## Aides de pilotage
- Départ : sauvegardes Switch `rdn19-avant-fleau`, juste avant le Fléau.
- Objets donnés (`give`) : flèches en bois, de glace et explosives, fées, arcs de garde royale (chacun casse après
  une vingtaine de tirs).
- Téléportations : devant l'unité, vers les postes de tir, à portée du boss pour lancer la bombe ou tirer.
- Pilotes : `blight_bow.py` (phase 1), `fireblight_p2.py` (phase 2), `equip_bow.py` (menu normal du jeu).
- Aucun PV, drapeau ou récompense n'a été écrit.

## Défaut constaté, à corriger
**Le bouclier de feu n'est pas repris par un joueur qui recharge pendant la phase 2.** Au même instant, J1 voyait le boss
sans bouclier et J2, qui venait de recharger, le voyait avec. Pendant ce temps, aucune des deux parties n'a blessé le
boss (environ 80 flèches, dont plusieurs à bout portant). Le combat s'est débloqué quand l'autre joueur a rechargé à
son tour : les deux parties avaient alors le même bouclier, et la bombe suivante l'a brisé des deux côtés.

La cause exacte des flèches sans effet chez le joueur qui voyait le boss découvert n'est pas établie.

## Non vérifié
Trois joueurs ou plus, un joueur absent pendant la libération de Rudania sur PC, LAN et internet.
