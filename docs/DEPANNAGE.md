# Dépannage

Cherchez le message que vous voyez. Vos aventures et personnages ne sont jamais supprimés par ces manipulations.

## Installer

| Message | Que faire |
|---|---|
| « Windows a protégé votre ordinateur » | Le fichier n'a pas de certificat payant. Comparez sa somme avec `SHA256SUMS.txt`, puis « Informations complémentaires », « Exécuter quand même ». Laissez Defender actif. |
| « Il manque la mise à jour 1.9.0 du jeu » | Ajoutez le fichier de la mise à jour 1.9.0, en plus du jeu de base. |
| « Votre copie du jeu est abîmée » | Refaites la copie depuis votre console. |
| « Il manque de la place » | Libérez la place indiquée ou choisissez un autre disque. |
| « Un antivirus a peut-être retiré un fichier » | Regardez son historique, puis relancez l'installation. Ce qui est déjà fait est gardé. |
| « Vulkan est absent de ce PC » | Installez le dernier pilote de votre carte graphique. |
| « Windows refuse l'écriture » | Installez dans un dossier à vous, par exemple Documents. |

## Se connecter

| Message | Que faire |
|---|---|
| « Vos versions sont différentes » | Chaque joueur ouvre « Mises à jour » et installe la même version. |
| « L'hôte ne répond pas » | L'hôte doit avoir cliqué « OUVRIR LA PARTIE » et garder son lanceur ouvert. Sinon, un pare-feu bloque : « Diagnostic réseau », chez les deux. |
| « Le serveur de rendez-vous ne répond pas » | Réessayez plus tard, ou demandez à l'hôte son code long « SEAM-… ». |
| « Votre opérateur partage votre adresse publique (CGNAT) » | La liaison directe ne marchera pas. Le relais prend la suite s'il est disponible ; sinon, un VPN ou un autre hôte. |
| « Port UDP déjà utilisé » | Choisissez un autre port dans « Multijoueur ». |
| « connexion perdue, nouvel essai… » | Ne faites rien. Le jeu continue seul, et tout est remis d'accord au retour. |

## En jeu

- **Le partenaire a disparu quelques secondes** : la connexion a une coupure. Il revient seul.
- **Le jeu s'est fermé** : relancez-le depuis le lanceur. Vous repartez de votre dernière sauvegarde, et le groupe vous rend les étapes que vous aviez faites avec lui.
- **L'hôte est parti** : chacun continue dans son monde. La partie redevient commune quand l'hôte rouvre la même aventure. Aucun invité ne prend sa place.
- **Le jeu est lent** : baissez la définition dans les réglages du jeu et fermez les autres programmes 3D.
- **« Le jeu est encore ouvert »** : une fenêtre du jeu tourne toujours. Fermez-la, puis réessayez. Rien n'est modifié pendant ce temps.
- **Il pleut chez l'un et pas chez l'autre** : normal si vous êtes dans deux régions différentes.
- **Un doute sur ce que chacun reçoit** : voir [Ce que chacun reçoit](INTERACTIONS.md).

## Revenir en arrière

- **Le mod** : « Maintenance », « Revenir à la version précédente du mod ». Tous les joueurs doivent avoir la même version.
- **Une partie** : l'hôte ouvre « Mes aventures », puis « Revenir à une copie… ». Voir [Sauvegardes](SAUVEGARDES.md).

## Désinstaller

1. Pour garder vos aventures ailleurs, exportez-les d'abord depuis « Mes aventures ».
2. « Maintenance », « Retirer le mod » : le mod part, les sauvegardes co-op restent.
3. Windows, « Applications installées », « BOTW Seamless Coop (lanceur) », « Désinstaller ».
4. Il reste volontairement le dossier du jeu que vous aviez choisi à l'installation, et vos aventures dans `%LOCALAPPDATA%\BOTW-Seamless-Coop`. Ne les supprimez que si vous n'en voulez plus : c'est définitif.

## Un bug pendant la partie

1. **Tout de suite, appuyez sur F4** (ou menu Coop, « Signaler un bug », pour ajouter quelques mots). Le moment, la région et les objets proches sont notés.
2. Continuez à jouer, puis fermez le jeu normalement.
3. **Chaque joueur** ouvre le lanceur, « Paramètres », « Exporter les journaux ». Il faut ceux des deux : un défaut se voit souvent chez l'un et se crée chez l'autre.
4. Les journaux des deux joueurs portent le même numéro de session (`s`). Ils sont dans le dossier `diag` du jeu, un fichier par lancement.

À lire en premier dans un journal : `bug` (votre signalement), `desync` (les deux jeux ne sont pas d'accord), `reward` (récompense donnée, en attente ou déjà reçue), `authority` (qui fait bouger quoi), `net` (délai et pertes). Sans ligne `end`, le jeu s'est fermé brutalement. Détail : [contrat du journal](../telemetry/CONTRACT.md).

Rien n'est envoyé sans votre accord, et cette version n'a pas de serveur réglé.

## Demander de l'aide

« Maintenance », « Créer un rapport de bug ». Relisez-le avant de l'envoyer : il masque les secrets, votre nom et vos adresses. N'envoyez jamais `prod.keys`, vos fichiers du jeu ou votre fichier d'identité.
