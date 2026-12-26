# Plantage au rechargement en plein air (bêtas 5 et 6)

Niveau : E assisté. Un seul PC, deux copies du jeu, points préparés, manette pilotée. Aucun PV ni drapeau écrit.

## Ce qui se passait
Dans le monde ouvert, charger une partie depuis le menu ou mourir fermait le jeu. Trouvé en jouant les Ombres du château :
chaque joueur tué plantait au rechargement. Reproduit ensuite au domaine Zora avec « Charger » dans le menu Options.

## Cause
La réserve des fiches d'acteurs avait été portée de 3 à 24 Mo pour garder les vêtements du partenaire. Elle est prise sur
la même mémoire que la scène du monde ouvert (`OpenWorldStage`). Le jeu y crée en dernier un bloc de 7 Mo pour les lumières
(`act::ClusteredRenderer - DL Heap`) :

| Réserve des fiches | Place restante avant ce bloc | Résultat |
|---|---|---|
| 24 Mo (bêtas 5 et 6) | 3 031 Ko | bloc refusé, plantage au rechargement suivant |
| 10 Mo (bêta 8) | 17 367 Ko | bloc créé, environ 10 Mo de marge |

Les essais de la bêta 5 avaient été faits dans une Créature divine, où ce bloc n'existe pas : le défaut n'y paraissait pas.

## Essais
| Essai | 24 Mo | 10 Mo |
|---|---|---|
| Mort contre l'Ombre de vent du château | plantage dans les 8 cas (4 essais à deux) | 5 morts, aucun plantage |
| « Charger » au domaine Zora | plantage (1 essai) | 4 rechargements sur 4 |
| Les 420 vêtements puis les 508 armes et objets tenus, dans la même partie | non refait | 1,9 Mo encore libre dans la réserve |

`SAVAGEWIND_COOP_HEAPWATCH=1` nomme maintenant aussi les réserves que le jeu ne peut pas créer.

## Non vérifié
Deux PC, longue partie. L'entrée dans un sanctuaire détruit la même scène ; elle n'a pas été essayée avec l'ancien réglage.

## Livraison
Bêta 8 publiée le 26 décembre. Avec une copie d'essai de la bêta 6 et le vrai serveur de mises à jour : le lanceur se met à
jour, se rouvre, puis installe le mod bêta 8 ; vérification des fichiers correcte. Avant publication, avec la bêta 8 installée
par le lanceur, l'hôte puis l'invité ont rechargé leur partie en plein air sans plantage.
