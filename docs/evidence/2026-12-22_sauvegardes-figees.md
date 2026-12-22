# Sauvegardes figées : cause et correctif (22/12/2026)

Niveau : E, deux instances locales (run `s9-naboris`), et lecture du code du jeu 1.9.0.

## Le défaut
Un fichier de sauvegarde était daté de maintenant, mais contenait l'ancienne partie, au bit près (position, sac, drapeaux). Une fois commencé, le défaut durait : le vrai menu pause écrivait lui aussi l'ancien contenu.

## La cause
Le jeu écrit la sauvegarde depuis une copie de ses drapeaux (`GameDataMgr +0xc00`). Pendant l'écriture, le bit `0x100000` de `+0xc18` gèle cette copie. Seule la fin de la dernière tâche de fichier (`0x7000d4a664`) retire ce bit.

Pour une sauvegarde manuelle, cette dernière tâche est l'image de l'emplacement, prise à l'ouverture du menu pause. Une sauvegarde demandée par le code n'a pas d'image : `0x70011522bc` refuse la tâche vide, et le bit reste levé.

Deux appels sont concernés :
- l'option « l'hôte sauvegarde pour tous » de Savage Wind, chez l'invité. **De vrais joueurs pouvaient donc perdre leur progression** ;
- notre commande de test `coop sv save`.

## Le correctif (SAVETHAW)
Quand le gestionnaire de sauvegarde et la tâche de fichier sont tous deux au repos depuis 0,1 s, le mod retire le bit, comme le jeu l'aurait fait. `SAVAGEWIND_COOP_SAVETHAW=0` le désactive.

## Essais
Une pomme est ajoutée avant chaque sauvegarde, puis relue dans le fichier.

| Essai | Sans correctif | Avec correctif |
|---|---|---|
| L'hôte sauvegarde, l'invité suit (4 fois) | 87, 87, 87, 87 : trois sauvegardes perdues | 83, 84, 85, 86 : justes |
| `coop sv save` et autosauvegarde, J1 puis J2 (14 fois) | reste figé après la première | 14 justes sur 14 |

Un essai antérieur a montré le même contenu périmé par le vrai menu pause, une fois la copie gelée.

## Limites
- L'image de l'emplacement de l'invité n'est pas renouvelée par une sauvegarde de l'hôte ; elle reste l'ancienne.
- Les essais des sprints précédents qui utilisaient `coop sv save` ont pu relire une partie plus ancienne. Ils n'ont pas été repris un par un.
- Non testé à trois joueurs ni entre deux PC.
