# Test à deux sur deux PC

Ce test n'a pas encore été fait entre deux maisons. A héberge, B rejoint. Idéalement, chacun chez soi.

En cas d'échec, envoyez :
- le numéro de l'étape ;
- ce que vous avez vu (capture d'écran sans le code ni le mot de passe) ;
- l'heure ;
- le rapport créé par « Maintenance », « Créer un rapport de bug », sur les deux PC.

Le rapport reste sur votre PC. Relisez-le, puis joignez-le vous-même. N'envoyez jamais `prod.keys`, vos NSP ou votre fichier d'identité.

## Préparation
1. A et B installent le jeu. Attendu : « Le jeu est prêt. » Notez la durée.
2. A et B choisissent un pseudo différent. Attendu : « Prêt à jouer » sur « Accueil ».
3. A et B ouvrent « Mises à jour ». Attendu : même version du lanceur et du mod.
4. A et B cliquent « Diagnostic réseau ». Attendu : pas de blocage.

## Connexion
5. A crée une aventure, clique « OUVRIR LA PARTIE ». Attendu : un code court. Si le code est long, notez-le comme échec du serveur.
6. A clique « LANCER LE JEU ». Une aventure neuve commence toute seule ; sinon A charge sa partie.
7. B colle le code et clique « REJOINDRE ». Attendu : B apparaît dans le salon chez A.
8. Notez « direct » ou « par le relais » et le nombre de ms.
9. B lance le jeu dès que l'hôte est « en jeu ». Attendu : les deux joueurs se voient. Dans une aventure neuve, passez l'introduction en même temps : vous vous réveillez au même endroit.

## Jeu
10. Marchez et courez ensemble pendant 10 minutes. Attendu : mouvements fluides, sans déconnexion.
11. Combattez un même groupe d'ennemis. Notez tout décalage.
12. B vérifie son inventaire. Attendu à la première visite : ni Épée de Légende, ni armure.
13. B ramasse un objet, puis attend l'enregistrement du jeu ou enregistre. Attendu : aucun message de refus.

## Reprise
14. B ferme le jeu et attend « Partie terminée, tout est enregistré. » Puis B rejoint de nouveau. Attendu : l'objet est toujours là.
15. B ferme brutalement son jeu (Gestionnaire des tâches), puis relance. Attendu : personnage à la dernière sauvegarde.
16. A ferme brutalement son jeu et son lanceur, puis rouvre la même aventure. Attendu : même code, B se reconnecte ou rejoint de nouveau, rien de confirmé n'est perdu.
17. B coupe son réseau 30 secondes. Attendu : « connexion perdue, nouvel essai… », puis retour.

## Contrôle
18. A clique « Retirer » sur B. Attendu : B sort, puis peut revenir.
19. A clique « Bloquer ». Attendu : B est refusé. A le débloque ensuite page « Mes aventures ».
20. A clique « Copier maintenant », joue un peu, puis quitte la partie, ferme le jeu et fait « Revenir à une copie… ». Attendu : le monde et les deux personnages reviennent ensemble.
21. Facultatif : une partie de 1 heure. Notez les coupures et les ralentissements.