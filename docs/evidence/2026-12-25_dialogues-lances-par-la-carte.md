# Dialogues lancés par la carte (25 décembre 2026)

Niveau : E assisté. Un seul PC, deux copies du jeu reliées par le lanceur, manette pilotée par script. Les aventures sont des **copies** d'une aventure naturelle prise après le Plateau : ce sont des points préparés, pas une campagne. Les joueurs sont amenés sur place par téléportation, et la tenue gerudo leur est donnée par commande. Aucun drapeau d'histoire n'est forcé.

## Ce qui n'allait pas

Certaines scènes importantes ne commencent pas en parlant à quelqu'un : la carte les lance quand un joueur entre dans une zone. Quatre défauts trouvés en jouant :

1. Le lieu de rendez-vous restait là où le premier joueur était entré. S'il avançait, les deux joueurs côte à côte lisaient « Rejoignez le lieu (33 m) ».
2. Le jeu ne redemande pas toujours la scène à un joueur resté dans la zone : après l'accord de tous, rien ne la relançait.
3. Six scènes n'étaient pas soumises à l'accord de tous : l'accueil de Sidon au domaine Zora (trois accès), l'audience du roi Zora, les premiers mots d'Impa et les remerciements de Riju.
4. Chez Riju, le second joueur voyait la cinématique mais pas la conversation qui suit.

La liste vient maintenant de l'examen de tous les `EventTag` des cartes du jeu (445 entrées), croisés avec les drapeaux des quêtes principales. Les scènes d'action (Montagne de la Mort, Créatures divines, Épée de légende) restent hors de cette liste : elles suivent les cinématiques partagées.

## Essais à deux après correction

| Scène | Résultat |
|---|---|
| Sidon, pont d'Inogo (`Demo401_0`) | Premier joueur parti plus loin, second à côté de lui : accord 2/2, scène complète chez les deux, 2 réponses identiques, un remède électro chacun |
| Sidon, entrée du domaine (`ZoraArrival2`) | Une seule invitation, complète chez les deux |
| Audience du roi Zora (`Demo344_0`) | 6 minutes, 5 réponses identiques, le second joueur attend le choix du premier ; une armure Zora chacun |
| Impa (`Demo380_0`) | Le jeu ne redemande rien : la scène part d'elle-même après l'accord, complète chez les deux |
| Riju (`Npc_oasis003 / Demo176_0`) | Avant correction : cinématique seule chez l'hôte. Après : complète chez les deux, 1 réponse identique |
| Impa, refus de l'hôte (Bas deux fois) | Rien ne commence, les deux sont prévenus ; rouvrir la porte redemande aussitôt, puis la scène se joue en entier |

Le refus puis la scène complète chez Impa ont été joués avec la bêta 6 installée par le lanceur depuis la bêta 5 (serveur de mise à jour local).

## Remerciements du roi Zora et joueur qui ne répond pas

Point préparé `ruta-liberee-mipha`, protocole 245, même méthode.

| Essai | Résultat |
|---|---|
| Remerciements du roi (`Demo344_4`), l'hôte à 60 m rejoint par la téléportation choisie | Complets chez les deux, 1 réponse identique, « Vah'Ruta » terminée chez les deux |
| Même scène avec la sauvegarde J2 d'origine | Écran noir chez ce joueur. Cause : cette sauvegarde de l'ancien mod Switch a l'étape 5 de la quête sans les étapes 2 et 4. Avec ces deux étapes remplies dans une copie, la scène avance. Quand on échange les sauvegardes, le blocage suit la sauvegarde. |
| Celui qui choisit ne répond plus | Avant : attente sans fin. Après : rien avant 45 s, puis le bandeau propose « Bas (maintenir) : votre réponse compte pour tous » ; la scène se termine et la quête est validée |
| Il revient ensuite et valide à son tour | Il reçoit la réponse déjà donnée, scène complète chez les deux |

Une sauvegarde qui aurait un tel trou dans ses étapes bloquerait encore son joueur ; sur PC, l'invité reçoit la sauvegarde de l'hôte et ce cas n'a pas été rencontré.

## Trois et quatre joueurs

Même point préparé, trois puis quatre instances sur un seul PC, 2026-12-26.

| Essai | Résultat |
|---|---|
| Trois joueurs, deux « oui » | Bandeau 2/3 avec le nom du joueur attendu, rien ne commence |
| Un joueur retire son « oui » (Bas deux fois) | Annulé pour les trois, chacun est prévenu ; on peut redemander en revenant |
| Trois « oui », le joueur qui choisit lit trois fois plus lentement | Scène complète chez les trois, même réponse, quête terminée chez les trois |
| Coffre du roi, ouvert par un seul | Une lance d'écailles radieuse pour chacun (0 → 1), rien de plus en réessayant |
| Quatre joueurs, trois « oui » | Rien ne commence avant le quatrième |
| Celui qui choisit ferme le jeu pendant que trois attendent sa réponse | Les trois reprennent la main en moins de 12 s et finissent la scène ; quête terminée chez les trois |

Non vérifié : les remerciements de Riju après sa Créature divine, cinq joueurs ou plus, deux PC. À la fin d'une scène, les deux Link sont au même endroit, l'un dans l'autre, jusqu'à ce que l'un bouge.
