# Remise du masque du Tonnerre à Riju sur PC, 21 décembre 2026

Niveau E, essai assisté sur deux processus Windows en boucle locale, protocole 243. Le point de départ naboris-retour-riju fournit deux copies distinctes. Les deux ont déjà Electric_Relic_GetBack. Cet essai ne rejoue pas le combat contre Kohga ni l’ouverture du coffre.

## Déroulement

1. Lancement par run_multi.ps1 sans téléportation, G6 activé, commandes de diagnostic locales. Premier passage de 175 s pour reconnaître le palais et sauvegarder J2 par coop sv save. Redémarrage de 360 s avec -Keep. J2 recharge le slot 3, mais le jeu le replace près de l’entrée de la cité. J1 recharge le slot 2.
2. Avant le dialogue, coop pouch Obj_Armor_115_Head retourne un masque parmi 27 types chez J1 et aucun parmi 26 types chez J2. Les deux sauvegardes ont Electric_Relic_Deliver à zéro.
3. Déplacement de J2 par stick et recentrage ZL. Entrée dans le palais, escalier à droite du trône, passage devant la garde et deuxième escalier vers la terrasse. Interaction A avec Riju. Le journal de J2 montre Electric_Relic / Deliver_Npc_oasis003_Talk. Le jeu de J1, à 17 m, rejoint Demo347_6 / Helmet_Equipping via le système de cinématiques. Appuis A sur les deux jeux, puis X et + pendant le souvenir. Demo309_2 et Demo153_0 observés. Dialogue terminé avec A. Aucun drapeau ou objet imposé par l’outil.
4. Le journal de J1 indique « Obj_Armor_115_Head x1 left our pouch (1 -> 0) ». Les deux jeux inscrivent « helm handed to Riju done here ». Les deux inventaires ont désormais zéro masque. Les sauvegardes automatiques sont celles du slot 3 chez J1 et du slot 4 chez J2.
5. Contrôle du contenu des fichiers par read_pairs de gen_steps.py et CRC32 des noms. Ordre des colonnes ci-dessous, Electric_Relic_Deliver, IsPlayed_Demo347_6, Electlic_Relic_raimeinokabuto, Demo347_2RougeGenFlg, RemainsElectric_2nd, IsPlayed_Demo153_0, RemainsElectric_1st.

| Profil | Avant | Après |
|---|---|---|
| J1 | 0 0 0 0 0 0 1 | 1 1 1 1 1 1 0 |
| J2 | 0 0 0 0 1 0 0 | 1 1 1 1 1 1 0 |

Après coop sv load 3 chez J1 et coop sv load 4 chez J2, G6 indique verified (0 entries) des deux côtés. Nouvelle interrogation des deux inventaires, 26 types et aucun masque chacun. check_trade_marker.py confirme les empreintes des trois marqueurs. Le retrait a eu lieu dans la scène partagée. Ce résultat ne démontre pas à lui seul la remise à grande distance ou hors connexion.

## Catalogue G6

Le contrôle en lecture seule compare les lignes non équipées du sac avec items_by_actor, le type et le caractère empilable. J1 a 2 armes, 4 arcs, 2 piles de flèches, 1 bouclier et 4 piles de matériaux reconnus, une entrée exclue. J2 a respectivement 2, 3, 3, 0 et 4, aucune exclusion. Les mêmes comptes reviennent après chargement. Aucune modification du sac par G6. Ces comptes ne vérifient pas les bonus et ne prouvent aucun don. La suite de 32 contrôles passe, dont les tests synthétiques du catalogue pour les cinq familles, les noms inconnus, les types, les piles et les valeurs nulles.
