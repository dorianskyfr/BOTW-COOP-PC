# Étapes de quête qui disent seulement « un essai est en cours » — 27 décembre 2026

## Comment le défaut a été trouvé

Après l'épreuve de la Tétralame, toutes les étapes partagées ont été comparées aux scripts du jeu : lesquelles le jeu efface-t-il
lui-même ? Il le fait de deux façons, un drapeau éteint ou un « retour en arrière » de la quête. Résultat :

| Quête | Étapes effacées à l'échec | Avant | Maintenant |
|---|---|---|---|
| Course de phoques | en course, arrivé | partagées et notées au journal | propres à chacun ; le prix reste commun |
| Épreuves de Gaman | toutes les petites étapes | idem | propres à chacun ; l'épreuve gagnée reste commune |
| Camp goron, bouclier de Kolog | « terminé » est posé dès le départ de l'essai | la quête paraissait finie chez l'autre dès le départ | envoyé seulement si l'essai est gagné |
| Leurs revanches | tout | idem | propres à chacun |
| Première épreuve d'Oaki | arrivé | idem | propre à chacun ; la fin reste commune |
| Île Finalis, bouteille à la mer | la fin | commune | inchangé : c'est un vrai résultat |
| Assaut de Rudania | combat | étapes collectives, déjà jouées | inchangé |
| Assaut de Ruta, épreuve de la Tétralame, épreuve de l'Épée | | | déjà propres à chacun |

Conséquence visible de l'ancien défaut, déduite du code : un essai raté restait « en cours » chez le partenaire, et le journal pouvait le
remettre chez le joueur lui-même au chargement suivant. Elle n'a pas été reproduite en jeu.

## Vérifié

**Essai assisté**, deux jeux sur un PC : les drapeaux sont posés par commande. **Aucune de ces courses ni épreuves n'a été courue.**

| Situation | Joueur | Partenaire |
|---|---|---|
| Essai du camp goron en cours | « terminé » posé | rien |
| Essai perdu | effacé | rien |
| Essai gagné | reste | reçu quelques secondes après |
| Course « en cours » alors que personne ne court (partie touchée avant) | remise à zéro en 5 s | rien |
| Course réellement en cours (déplacement interdit) | gardée | rien |

La relecture indépendante a trouvé qu'avec « l'hôte sauvegarde pour tous », la première version ne marchait pas chez un invité, et
arrêtait sa course. Le signe retenu est l'interdiction de se téléporter, que le jeu pose pendant ces essais et que le mod ne touche pas.

Limites : un partenaire resté sur une version plus ancienne envoie encore « terminé » dès le départ. Un essai gagné dans les trois secondes
avant une fermeture brutale du jeu n'est pas envoyé.

`SAVAGEWIND_COOP_ATTEMPTS=0` : comme avant. Tests : `tests/test_seamless_attempts.c`.
