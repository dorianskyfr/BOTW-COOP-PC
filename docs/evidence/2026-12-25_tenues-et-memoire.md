# Vêtements du partenaire : cause mémoire trouvée (25 décembre 2026)

Niveau : E assisté. Un seul PC, deux copies du jeu, manette pilotée. Départ : sauvegardes préparées `rdn19-avant-fleau`
(Rudania, juste avant l'Ombre de feu). Joueurs placés dans l'arène par téléportation. Aucun PV ni drapeau écrit.

## Ce qui se passait
Contre les Ombres de Ganon, le mod retirait les vêtements et les cheveux du partenaire, car le jeu plantait sinon.
Une sonde (`SAVAGEWIND_COOP_HEAPWATCH=1`) nomme maintenant chaque réserve de mémoire du jeu qui refuse un bloc.

| Réserve du jeu | Taille | Constat |
|---|---|---|
| `EmergencyHeap`, secours unique de tous les acteurs | 5 Mo | Sur 479 acteurs chargés, seuls les 3 vêtements du partenaire y puisaient : 711 Ko pour une tenue ignifugée |
| `TmpActorParamMgr`, fiches des acteurs déjà vus | 3 Mo | Jamais vidée : pleine après une quarantaine de vêtements différents, puis plantage (reproduit) |

Le lien entre la première réserve et les plantages d'origine contre l'Ombre de feu est une déduction : l'ancien plantage n'a
pas été reproduit sur PC. Le second plantage a été reproduit, avec la réserve pleine juste avant.

## Corrections
- Chaque vêtement reçoit assez de mémoire à lui (`Co-op/build_overlay.py`) : 0 Ko pris dans le secours.
- La réserve des fiches passe à 24 Mo (`SAVAGEWIND_COOP_PARAMHEAP=0` : taille d'origine). **Trop grand : ramené à 10 Mo le 26 décembre**, voir [le plantage au rechargement](2026-12-26_plantage-rechargement.md).
- Les vêtements restent pendant les combats (`SAVAGEWIND_COOP_ARMORBOSS=1` : comme avant).
- Un partenaire qui arrive n'est montré qu'une fois habillé et coiffé (`SAVAGEWIND_COOP_DRESS=0` : comme avant).

## Essais
| Essai | Résultat |
|---|---|
| Les deux joueurs habillés face au boss, vus des deux côtés | oui (image) |
| Débordement des vêtements, boss chargé, chez les deux | 711 Ko avant, 0 après |
| 6 rechargements, tantôt l'hôte, tantôt l'invité, l'autre face au boss | aucun plantage, tenue complète au retour |
| Trois joueurs dans l'arène | chacun voit les deux autres habillés |
| Les 420 vêtements créés l'un après l'autre | plantage vers le 42e avant ; tous essayés après, 400 lus sans débordement |
| Les 508 armes et objets tenus | 498 lus, aucun débordement |
| Création bloquée 5 s juste après l'arrivée du partenaire | seul son nom est visible, puis il apparaît habillé |

Sept vêtements ont été refusés par le jeu : les trois pièces `Armor_500`, les trois `Armor_501` et `Armor_502_Upper`. La raison
n'est pas établie.

## Non vérifié
Une victoire complète avec les vêtements gardés, les trois autres Ombres, plus de trois joueurs, une longue partie.

![Chaque joueur vu par l'autre, face à l'Ombre de feu](2026-12-25_tenues-boss.jpg)
