# Ombre d'eau de Ganon sur PC (Sprint 5), combat partiel

Niveau : **E partiel** (test en jeu assisté, deux instances sur une seule machine). Le Fléau **n'est pas vaincu** sur PC.

## Préparation

- Run `s5-ruta-fleau3`, deux instances du même exe coop-dist (J1 hôte, J2 invité). Les deux démarrent du point de
  contrôle Switch `ruta-ombre-arc`, l'autosauvegarde prise au début du combat.
- Interventions de pilotage (outil `blight.py` et commandes du port de contrôle) :
  - téléportations assistées près du boss et sur la plateforme de la phase 2 ;
  - `give Animal_Insect_F` (fées) avant les essais, parce que J1 n'a que 3 ou 4 cœurs ;
  - `give BombArrow_A`.
- Aucune écriture des PV, des drapeaux ni des récompenses.

## Résultats

| Point | Résultat |
|---|---|
| Déclenchement du combat sur PC (`Demo044_0 / PGanonAppearAgain`) | Oui |
| Dégâts de J1 en phase 1 (corps à corps, 58 par coup, puis une flèche bombe) | 800 → 337 |
| Dégâts conservés après les game over de J1 (`own 463`) | Oui |
| J2 entre dans l'arène et reçoit le boss à 337/800 (`theirs 463`) | Oui, synchronisation des PV |
| Scène de phase 2 (`Demo712_3`) lancée par J2 et partagée à J1 | Oui |
| Autorité du boss | J2 simule le boss (`guest runs 1`), J1 le suit (`following`), cible `Dm_CoopLinkS` |
| Phase 2 jusqu'à 0 PV, coup final unique, victoire, réceptacle, unité centrale | **Non atteints** |

![Phase 2 vue par J1](2026-12-21_ombre-eau-phase2-pc.png)

## Blocage de la phase 2

- Sous le pilotage automatique, J1 est touché sans arrêt sur la plateforme (`Chemical_Attack`, `Throw_Ice_Bullet`).
  Il ne garde pas l'arc bandé : ZR est bien tenu (`input` donne `zr:true`), mais le nombre de flèches ne baisse pas.
- En descendant de la plateforme, Link glisse dans l'eau, où le corps à corps est impossible.
- La suite demande une manette humaine, ou un pilote qui gère le Cryonis et le Stasis comme l'indique le jeu.

## Corrections trouvées pendant ce combat

- **Attente de scène partagée.** J2 avait une scène de tutoriel ouverte (`Demo049_0 / Guide_ShortCutBow`), et le
  thread de jeu de J1 restait figé 120 s sur `PGanonAppearAgain`. Désormais, après 5 s, l'invité occupé envoie un
  accusé « occupé » (`story.inc`) et l'autre joueur reprend.
- **Sortie de la Créature.** Quand J2 quittait Ruta, la règle « sortir ensemble » ramenait J1 à l'entrée en plein
  combat. En mode Seamless, chacun reste à sa place (`gate.inc`).

Les deux corrections sont compilées. Les tests automatiques passent (32/32). Leur effet en jeu reste à revoir dans
le prochain combat de Fléau.
