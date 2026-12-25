# Plateau du Prélude à deux, aventure neuve (2026-12-25)

Deux jeux sur **un seul PC** (deux instances locales, liaison directe), commandés par une manette simulée. Ce n'est pas un
essai sur internet ni une partie jouée à la main. Les commandes hors manette sont notées ci-dessous.

## Vu en jeu
| Moment | Résultat |
|---|---|
| 4 sanctuaires | entrés à deux ; chacun prend son module à la borne ; la scène de fin joue chez les deux, lancée par l'hôte ou par l'invité |
| Emblèmes du triomphe | 4 chacun, lus sur l'écran de chargement et dans la sacoche ; aucun doublon |
| Cinetis | un engrenage figé par l'un est arrêté chez les deux ; un boulet figé garde la même place |
| Cryonis | un pilier créé par l'un existe chez l'autre, qui peut y grimper ; la grille et la bascule soulevées par la glace ont la même position |
| Petit gardien | vaincu à deux, mort dans les deux jeux ; chacun a son butin |
| Retour du vieillard après le 4e sanctuaire | attend le oui des deux ; les deux lisent à des vitesses différentes ; chacun est libre dès qu'il a fini |
| Mort juste après ce dialogue | l'étape de quête est rétablie au rechargement |
| Repos au feu | vote, le temps passe pour les deux, personne n'est déplacé |
| Sauvegarde manuelle de l'hôte | faite aussi chez l'invité ; reprise au même endroit après fermeture des deux jeux |

## Défauts trouvés et corrigés
- **Copie noyée (FOEKEEP)**. Un petit gardien dans 0,5 m d'eau disparaissait chez l'hôte avec un butin, à pleine vie, et
  continuait de tirer chez l'invité. Reproduit 3 fois ; cause lue dans l'appel du jeu (dégât 0x15/0x20, test de noyade). Après
  correction, même scène : la copie reste et suit l'autre jeu, puis le combat se termine chez les deux.
- **Tir figé (BEAMSTUCK)**. La copie d'un tir à 1,2 m restait en l'air. Corrigé et compilé ; pas encore revu en jeu.
- **Vote fantôme**. Le vote d'une visite déjà vécue suivait les joueurs après une mort. Corrigé ; pas encore reproduit exprès.
- **Objets repris (RELOADGHOST)**. Compilé ; pas encore revu en jeu.

## Encore visible
- Les chaînes dorées de Cinetis sur un engrenage ne se voient pas chez le partenaire (elles se voient sur les boulets).
- Des boulets qui roulent peuvent avoir environ 2 s d'écart entre les deux jeux.

## Commandes hors manette
- Téléportation « vers le partenaire » du menu Co-op, demandée par la console pour l'invité.
- Diagnostic du gardien : les deux joueurs placés par `tp`, puis partie rechargée sans sauvegarder.
