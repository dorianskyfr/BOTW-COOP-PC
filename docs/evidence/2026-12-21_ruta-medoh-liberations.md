# Libérations de Ruta et de Medoh sur PC (Sprint 4)

Deux essais assistés en instances locales sur le même PC (RTX 3070), boucle locale, protocole 243. Les points de départ sont des points Switch où le Fléau a été vaincu sur Switch, sous Eden. **Aucun Fléau n'a été vaincu sur PC pendant ces essais.** Les activations de l'unité centrale, les cinématiques, la libération collective, les récompenses et les sauvegardes ont eu lieu sur PC.

Interventions des outils, toutes documentées ici :

- placement de J1 devant l'unité centrale par `tp` (Ruta : 0 / 3,5 / −58,4 ; Medoh : −1,3 / 18,3 / 20,8) ;
- orientation de la caméra par `look`, entrées A, haut et stick par le port de contrôle ;
- J3 placé à Cocorico par `goto kakariko` : il était mort de chaleur au point `rudania-depart`, sans équipement ignifugé ;
- sauvegardes manuelles par `coop sv save 5`.

Aucun PV, drapeau, cœur, objet ou résultat de combat n'a été écrit par les outils.

## s4-ruta-lib : trois instances

| Joueur | Point Switch | Situation |
|---|---|---|
| J1 | ruta-ombre-vaincue / j1 | Ombre d'eau vaincue, réceptacle pris, Ruta non libérée |
| J2 | ruta-ombre-vaincue / j2 | Même état, dans Ruta, à 78 m de J1 |
| J3 | rudania-depart / j2 | Loin (2 561 m), Ruta non libérée, 4 cœurs |

### Ce que fait chaque joueur

- **J1** active l'unité centrale : Activer, puis `Demo044_0 / ClearRemainsWater`. Les cinématiques de Mipha et de la sortie suivent, puis l'arrivée au domaine Zora.
- **J2** reçoit la scène partagée de l'upstream. Son jeu affiche aussi « Voulez-vous l'activer maintenant ? », avec Annuler présélectionné. J2 choisit Activer : il voit ses cinématiques, arrive au domaine et obtient sa Prière de Mipha.
- **J3** n'a aucune scène : « another area; 2561 m ». Après sa réapparition, le journal applique `Clear_RemainsWater`. G4 lui donne la Prière de Mipha et un réceptacle (16 → 20 quarts), puis règle `Find_4Relic_1stClear`.

### Résultats

Un seul exemplaire de la Prière par joueur. Le jeu n'en accepte pas un second (« pouch 1 -> 1 »).

Les trois sauvegardes `coop sv save 5` contiennent toutes les valeurs suivantes :

- `Clear_RemainsWater`, `IsGet_Obj_HeroSoul_Zora`, `IsPlayed_Demo122_0`, `Get_HeartUtuwa_Water` et le drapeau du réceptacle valent 1 ;
- `MaxHartValue` vaut 20.

### Défaut trouvé et corrigé

Les étapes `Find_4Relic_1stClear` à `4thClear` étaient partagées comme étapes de quête. L'étape posée par J3 est arrivée chez J1 avant sa propre scène. Le jeu de J1 a donc inscrit sa première libération comme la deuxième, et `2ndClear` est parti chez tous. Les trois sauvegardes avaient `2ndClear` après une seule Créature. Avec ce décalage, la suite aurait été faussée, par exemple le compte des Créatures libérées ou l'arène des Lynels (`BattleArena`).

Correction : `seamless_flag_own()` dans `seamless_rewards.inc`. En mode Seamless, ces quatre étapes restent propres à chaque partie. Elles ne sont ni partagées, ni inscrites au journal, ni acceptées d'un journal reçu. Le rattrapage G4 règle désormais toutes les étapes de 1 à N.

## s4-medoh-lib : deux instances, binaire corrigé

| Joueur | Point Switch | Situation |
|---|---|---|
| J1 | medoh-fleau-vaincu / j1 | Fléau du Vent vaincu sur Switch, réceptacle non pris, Ruta non libérée dans cette sauvegarde |
| J2 | ruta-liberee-mipha / j1 | Domaine Zora, Ruta libérée, 5 cœurs |

### Ce que fait chaque joueur

- **Rattrapage à l'arrivée.** Le journal de J2 contient Ruta, déjà présente dans sa sauvegarde. J1 la rattrape : Prière de Mipha, réceptacle (16 → 20) et `Find_4Relic_1stClear`. C'est le cas d'un joueur qui rejoint une partie plus avancée.
- **J1** active l'unité centrale de Medoh et voit les scènes de Revali. En quittant la Créature, il reçoit de G4 le réceptacle qu'il n'avait pas ramassé (20 → 24).
- **J2**, à plus de 3 000 m, reçoit la Rafale de Revali, un réceptacle (20 → 24) et `Find_4Relic_2ndClear`, son rang réel.

### Sauvegardes et rechargement

Les deux sauvegardes concordent :

- `Clear_RemainsWater` et `Clear_RemainsWind` à 1 ;
- les deux pouvoirs ;
- les deux réceptacles ;
- `MaxHartValue` à 24 ;
- `1stClear` et `2ndClear` à 1, `3rdClear` à 0.

**Rechargement.** Les deux jeux sont relancés avec `-Keep`, sur leur propre sauvegarde. Les journaux sont relus (14 et 7 entrées) et aucune récompense n'est redonnée. L'image de J2 montre 6 cœurs, la Prière et la Rafale ×3.

![J2 après rechargement](2026-12-21_medoh-j2-rechargement.png)

![J2 dans la scène partagée de Ruta](2026-12-21_ruta-j2-scene-partagee.png)

## Limites

- **Fléaux.** Aucun combat de Fléau sur PC : la victoire unique jouée sur PC reste à démontrer.
- **J2 dans la même Créature.** Son jeu lui redemande de confirmer. Le cas « Annuler » n'est pas testé : J2 garde alors une Créature libérée chez lui, et son unité est peut-être encore active.
- **Rudania et Naboris.** Non rejoués ici.
- **Réseau.** Aucun essai en LAN ou par VPN.
