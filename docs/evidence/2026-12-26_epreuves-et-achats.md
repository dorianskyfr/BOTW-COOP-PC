# Morts, épreuves et achats uniques (26 décembre 2026)

Suite de [coffres et duplications](2026-12-26_coffres-et-duplications.md). Publié dans la bêta 12. Protocole 246 inchangé.

**Conditions** : deux vrais jeux sur un seul PC. Déplacements, chutes mortelles et objets de départ par les outils de test. Ce n'est ni un essai entre deux maisons, ni une partie jouée normalement.

## Le défaut le plus grave

Mourir pendant l'épreuve de l'Île Finalis vidait le sac : 19 sortes d'objets sur 24 perdues, reproduit en jeu. **La bêta 11 a ce défaut.** Le jeu met le sac de côté pendant l'épreuve, et le mod prenait le sac de l'épreuve pour le nôtre. L'Épée de légende (épreuves) et les Fléaux rejoués du DLC utilisent le même mécanisme.

## Corrigé

| Problème | Effet | Vérifié |
|---|---|---|
| Mort pendant une épreuve qui retire le sac | Sac vidé | jeu (Île Finalis) ; test |
| Épreuve avec l'inventaire partagé | Sac de l'ami touché | jeu ; test |
| Épreuve commencée avant la coop | Objets envoyés à l'ami à la fin | test |
| Mort après un achat ou un cadeau unique (maison, grandes fées, habitants) | À payer une deuxième fois, ou reçu deux fois | jeu |
| Médailles de Kilton, harnais, fagots de bois | Oubliés après une mort | jeu |
| Argent de Kilton | Revenu à l'ancienne valeur après une mort | jeu |
| Emblèmes ou noix dépensés pour une amélioration absente de la sauvegarde | Perdus | jeu ; test |
| Emplacement d'Hestu avec la progression partagée | Perdu après une mort | jeu |
| Sauvegarde choisie juste après une mort | Ancien sac posé sur cette partie | test |

295 interrupteurs du jeu sont concernés par les achats et cadeaux uniques. Leur liste est faite par `tools/seamless/gen_paid.py` à partir du jeu de l'utilisateur ; elle ne contient que des noms.

## En jeu

| Essai | Résultat |
|---|---|
| Mort de l'hôte sur l'Île Finalis | Ses 24 objets gardés |
| Épreuve recommencée par les deux, puis abandonnée | Sac entier rendu, rien envoyé à l'autre |
| Même mort de l'invité, inventaire partagé | Sac de l'hôte intact, les deux sacs identiques au retour |
| Vraie prière à la statue du Temple du Temps, puis mort | Cœur gardé (le jeu sauvegarde après la prière), 1 emblème sur 5 |
| Même prière, sauvegarde d'avant remise à la main, puis mort | Cœur perdu, ses 4 emblèmes rendus |
| Porte et lit de la maison, une grande fée, argent de Kilton, médaille, selle, bois, puis mort | Tout est resté ; rien n'a changé chez l'ami |
| Progression partagée, emplacement d'Hestu, puis mort | Emplacement et noix justes |
| Inventaire partagé, cœur payé, puis deux morts | 4 emblèmes rendus une fois, les mêmes chez les deux |
| Même chose, l'ami parti | Rien n'est rendu : la sauvegarde fait foi, sans doublon |

Dans ces essais, les achats de la maison, de la fée et de Kilton sont posés par une commande de test. Seule la prière est un vrai achat.

## Revues

Deux revues indépendantes. La première a trouvé neuf points, tous traités. La seconde a trouvé trois défauts dans ces corrections, dont un doublon d'emblèmes, corrigés à leur tour.

## Pas couvert

- Île Finalis menée au bout (les trois orbes), épreuves de l'Épée de légende et Fléaux du DLC : pas joués.
- Épreuve commencée avant la coop et sauvegarde choisie après une mort : tests seulement.
- Trois joueurs et plus.

`SAVAGEWIND_COOP_TRIALBAG=0` coupe la protection des épreuves, `SAVAGEWIND_COOP_DEATHBAG=0` tout le retour du sac.
