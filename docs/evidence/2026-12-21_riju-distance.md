# Riju à 1 692 m et rechargement dans la même zone

Essai assisté s3-riju-far, protocole 243, deux instances PC locales pendant 320 s. Copies de nab11-casque/j1_coop3.sav et nab2-riju/j2_coop1.sav, Warp vide. Le coffre a été ouvert sur Switch avant l’essai. La réception de la progression, le dialogue, la remise et leur sauvegarde ont lieu sur PC. Aucun objet, aucun drapeau, aucune position ni aucun résultat de combat imposé par l’outil.

J1 est resté sur place. Seul J1 a Electric_Relic_GetBack dans le fichier de départ. Le journal de J2 applique sept drapeaux de récupération. Le filtre coop pouch Obj_Armor_115_Head montre un exemplaire chez J1 et aucun chez J2. Le joueur J2 rejoint la terrasse par le palais avec les sticks, ZL et A, lance Deliver_Npc_oasis003_Talk et avance les dialogues avec A. X et + pendant la vidéo. Le moteur de J1 décline Demo347_6 à 1 692 m, Demo309_2 et Demo153_0 à 1 694 m.

J2 enregistre la remise. Le journal de J1 indique « helm handed to Riju applied (player 1): 4 flags set, 1 cleared, handed item taken from our pouch ». Le compteur passe de 1 à 0. Le deuxième message de progression est reconnu comme déjà traité. Après les deux sauvegardes automatiques au slot 3 et après leur rechargement par coop sv load 3, les deux sacs ont zéro casque. Les marqueurs G6 sans transaction sont vérifiés.

Contrôle reproductible sur les quatre fichiers game_data.sav avec python -I tools/seamless/check_riju.py AVANT_J1 AVANT_J2 APRES_J1 APRES_J2. Slots 2, 2, 3 et 3 respectivement. Les huit valeurs attendues sont présentes sur les deux profils. Les mêmes fichiers de départ présentés comme résultats sont refusés. Les tests couvrent les divergences sur chaque indicateur pour chacun des deux profils.

## Régression et correction

Sur 30bd1cd, le rechargement supplémentaire du slot 2 chez J1 rendait un casque et laissait la remise désactivée. Le slot 4 écrit ensuite par coop sv save le confirme. Le profil G6 était rouvert avant la fin de la garde de rechargement. Le contrôle du journal dépendait du seul instant de placement, qui peut survivre à un rechargement dans la même zone.

Le passage du gestionnaire de sauvegarde en lecture invalide désormais le contrôle précédent. Le nouveau contrôle attend la fin de la lecture, de la transition et de la garde de rechargement, puis deux secondes de présence stable et un état calme du jeu.

Après recompilation et redémarrage avec -Keep, le slot 4 chargé sur J1 entraîne la lecture des huit lignes du journal et la restauration des deux entrées manquantes. La remise retire le masque. Même séquence que lors de la régression, chargement de 3 puis de 2 dans le même processus. Pendant le chargement du slot 2, l’ancienne copie contient temporairement un masque. Après la garde, le journal réapplique la remise (cinq activations et une désactivation) et le contrôle du sac retrouve zéro masque. Nouvelle sauvegarde manuelle en 4, vérification des marqueurs et des huit indicateurs sur les slots 4 et 3. Aucun échange G6 dans cet essai. Aucun test LAN ou VPN.
