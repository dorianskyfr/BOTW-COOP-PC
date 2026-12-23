# Multijoueur

## Le principe
Le PC de l'hôte garde le monde et le personnage de chacun. Le lanceur doit rester ouvert pendant toute la partie, car la liaison passe par lui. L'hôte lance son jeu en premier.

Tous les joueurs doivent avoir la même version. Sinon le lanceur le dit et propose de chercher une mise à jour.

## Code et mot de passe
- Code court : de la forme `ABC234-DEFGH-JKLMN`. Il reste le même d'une fois sur l'autre.
- Code long : affiché si le serveur de rendez-vous ne répond pas. Il contient vos adresses. Il marche en réseau local, par VPN ou avec un port ouvert.
- Mot de passe : facultatif, en plus du code. Envoyez-le par un autre moyen.

Ne donnez le code qu'à vos amis.

## Le salon
Le salon montre les joueurs, leur état et, pour les invités en ligne, le temps de réponse avec la mention « direct » ou « par le relais ». L'hôte choisit « JOUEURS AU PLUS » (2 à 8). L'interrupteur « Nouveaux joueurs admis » permet de refuser les inconnus.

Pendant l'attente, le bouton du jeu affiche « ATTENTE DE L'HÔTE ».

## Direct ou relais
- Les deux lanceurs se trouvent grâce à un petit serveur de rendez-vous.
- Ils essaient ensuite de se parler directement (UDP). Aucun port à ouvrir dans la plupart des cas.
- Si vos box l'empêchent, le serveur relaie la partie. Elle reste chiffrée d'un lanceur à l'autre. Le serveur ne voit pas vos sauvegardes en clair. Le relais ajoute un peu de latence.
- Seul l'IPv4 est pris en charge.

La page « Multijoueur » propose « Diagnostic réseau » et « Autoriser le lanceur (pare-feu) ». Si rien ne marche, essayez un VPN comme Tailscale ou ZeroTier.

## Règles
Elles se choisissent quand vous hébergez et restent avec l'aventure. Celles de l'hôte s'appliquent à tous. Les échanges d'objets entre joueurs sont désactivés. Le DLC à plusieurs est expérimental. Le chat vocal du jeu n'est pas testé.

## Dialogues importants
Quand un joueur parle à un personnage important, rien ne commence avant l'accord de tous les joueurs connectés. Un message s'affiche :
- Bas maintenu : rejoindre. Si vous êtes loin, maintenez une deuxième fois pour vous téléporter, ou venez à pied.
- Bas deux fois : plus tard. Rien n'a commencé et votre ami est prévenu.

Le menu co-op propose la même chose. Les marchands, auberges et discussions ordinaires restent individuels.

## Première visite d'un invité
L'hôte crée son personnage à partir de son aventure (histoire, sanctuaires, cœurs, runes), sans ses objets. L'invité n'a ni Épée de Légende ni armure.

## Si le jeu ou le PC de l'hôte plante
- Les invités voient « connexion perdue, nouvel essai… ».
- L'hôte rouvre la même aventure. Le jeu resté ouvert d'un invité peut se raccrocher tout seul.
- L'hôte garde la dernière sauvegarde qu'il a confirmée.

## Si un invité plante
- Son personnage reste chez l'hôte, à la dernière sauvegarde confirmée.
- Il clique de nouveau « REJOINDRE ».
- Une sauvegarde non confirmée est renvoyée si elle suit bien la version de l'hôte. Sinon elle est mise de côté sur son PC, dans un dossier `non-confirmees`, et la version de l'hôte la remplace.

À la fin, attendez « Partie terminée, tout est enregistré. » avant de fermer le lanceur.

## Retirer ou bloquer
Sélectionnez un joueur dans le salon.
- « Retirer » : il quitte la partie et peut revenir avec le code.
- « Bloquer » : il ne peut plus revenir dans cette aventure. Son personnage est gardé. Débloquez-le page « Mes aventures » avec « Débloquer ».

« Quitter la partie » ferme le salon.

## Changer de PC
1. Sur l'ancien PC : « Mon profil », puis « Exporter mon identité… ». Choisissez un mot de passe d'au moins 8 caractères.
2. Copiez le fichier `.seamless-id` sur le nouveau PC.
3. Sur le nouveau PC : « Importer une identité… ».

C'est l'identité qui retrouve votre personnage, pas le pseudo. Ce fichier et son mot de passe valent une clé : ne les partagez pas. Si l'hôte change de PC sans son identité, les invités reçoivent un avertissement avant de continuer.