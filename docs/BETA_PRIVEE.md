# Version d'essai : ce qui est validé, ce qui ne l'est pas

État au 27 décembre 2026, après la bêta 12.

## Installer et jouer
Un seul fichier à télécharger : `BOTW-Seamless-Coop.exe`. Le [guide de démarrage](GUIDE_DEMARRAGE.md) tient sur une page.

- [Multijoueur](MULTIJOUEUR.md) : code, salon, coupures, changement de PC
- [Sauvegardes](SAUVEGARDES.md) : où elles sont, copies, retour en arrière
- [Mises à jour](MISES_A_JOUR.md)
- [Essai à deux sur deux PC](DEUX_PC.md) : la liste à suivre, étape par étape

Windows peut afficher un avertissement SmartScreen, car le programme n'a pas de certificat payant. Vérifiez l'empreinte dans `SHA256SUMS.txt`, puis « Informations complémentaires » et « Exécuter quand même ». Ne désactivez aucune protection.

## Ce qui est validé
Tout a été joué **sur un seul PC, avec deux copies du jeu, en grande partie avec des outils de pilotage**. Aucun essai n'a encore été fait entre deux maisons. Détail par fonction : [matrice](MATRICE_VALIDATION.md).

| Contenu | État |
|---|---|
| Installation complète depuis des NSP, dans un dossier avec espaces et accents | faite sur un vrai jeu, 20 min 45 s |
| Mise à jour du lanceur, retour en arrière si la nouvelle version plante ou se fige | essai automatique avec de vraies fenêtres |
| Session par code, connexion directe par le vrai serveur | deux lanceurs sur un PC |
| Personnage d'un invité créé, enregistré et rendu par l'hôte | joué à deux |
| Plantage de l'invité, puis de l'hôte, et reprise | joué à deux |
| Aventure neuve, du réveil à la sortie du Plateau : 4 sanctuaires, statue, scène du roi, paravoile | joué à deux ([relevé](evidence/2026-12-25_plateau-a-deux.md)) |
| Ruta, Medoh, Rudania, Naboris : Fléau, libération, récompenses pour chacun | joué à deux |
| Ganon, Bête du Fléau, fin, générique, sauvegarde étoilée | joué à deux |
| Dialogues importants attendus par tous : vieil homme, Impa, Dorefah, Kaï, Riju (début) | joué à deux ([relevé](evidence/2026-12-23_dialogues-et-regles.md)) |
| Règles de l'aventure, activées et désactivées | joué à deux |
| Mode « Coopération libre » : histoire, coffres et dialogues propres à chacun | joué à deux, scène du roi comprise ([relevé](evidence/2026-12-25_cooperation-libre.md)) |
| Vêtements du partenaire gardés contre l'Ombre de feu | vu à deux et à trois ([relevé](evidence/2026-12-25_tenues-et-memoire.md)) |
| Lune de sang commune, voix de Zelda à distance, invitations aux combats | joué à deux |
| Assauts extérieurs de Naboris et de Ruta : un seul assaut pour tous | joué à deux ([Naboris](evidence/2026-12-27_assaut-naboris.md), [Ruta](evidence/2026-12-27_assaut-ruta.md)) |
| Les quatre Ombres du château | battues à deux |
| Coffres, achats et récompenses : une seule fois, même après une mort, une vieille sauvegarde ou un plantage | joué à deux et à trois ([coffres](evidence/2026-12-26_coffres-et-duplications.md), [sac](evidence/2026-12-26_un-seul-sac.md)) |
| Épée de légende et Épreuve de l'épée : chacun les siennes | joué à deux ([relevé](evidence/2026-12-27_epee-de-legende-et-epreuve.md)) |
| Huit joueurs | deux vrais jeux et six joueurs simulés |

## Limites connues
- Pas encore essayé : deux PC réels, relais par internet avec le jeu, huit vrais jeux, une aventure entière d'un bout à l'autre, Windows 10.
- La connexion directe dépend de vos box. Sinon, le relais prend la suite. IPv4 seulement.
- Le lanceur doit rester ouvert chez chacun pendant la partie.
- Un invité qui arrive dans une aventure avancée reçoit l'histoire, les cœurs et les pouvoirs, mais ni tenue, ni armes. L'Épée de légende, chacun la retire lui-même, avec ses 13 cœurs.
- Les vêtements de l'autre joueur sont maintenant gardés contre les Ombres de Ganon.
- Un arbre qui brûle ne brûle que chez celui qui l'a allumé. Le feu d'herbe est partagé au départ, sa propagation est calculée sur chaque PC.
- Dialogue important : celui qui l'a lancé choisit les réponses, chacun lit à son rythme. Buldo et l'Arbre Mojo n'ont pas été essayés.
- Pendant un mini-jeu chronométré, terminer la même quête chez l'autre joueur peut laisser le chronomètre affiché.
- Échanges d'objets entre joueurs : désactivés ([pourquoi](evidence/2026-12-22_g6-dons.md)).
- DLC : l'Ode aux Prodiges n'a pas été jouée jusqu'au bout. Mode Expert : pas de longue partie à plusieurs.
- Le moteur est Savage Wind 0.7.2-beta.1. Son propre programme de mise à jour (« SW Update ») ne doit pas être utilisé.
- L'anti-triche est limité : l'hôte vérifie qu'une sauvegarde est lisible, plausible et à jour, pas que chaque objet a été gagné.
