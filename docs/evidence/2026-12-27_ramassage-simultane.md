# Ramasser la même chose au même moment (27 décembre 2026)

Build : `merge-0.7.6`, protocole 246 inchangé. Deux ou trois vrais jeux sur **un seul PC**, reliés par une ligne lente simulée (`tools/seamless/pilot/udp_lag.py` : 120 ms par sens ; pour les essais marqués « pertes », 80 ms, 25 ms de variation et 5 % de paquets perdus). Les joueurs sont placés par des outils de pilotage, les ramassages passent par la touche du jeu. Ce n'est pas un essai par internet.

## Défauts trouvés et corrigés

| Défaut | Avant | Après |
|---|---|---|
| Sac commun ou butin unique : objet posé par la carte (champignon, plante) pris par deux joueurs à la fois | Compté deux fois | Une fois |
| Fruit cueilli sur sa branche, ou pomme tombée, pris à deux ou trois | Compté deux ou trois fois | Une fois |
| Poisson ou insecte posé par la carte, attrapé à deux | Compté deux fois | Une fois |
| Sac commun : deux joueurs prennent la même sorte d'objet à moins d'un quart de seconde d'écart | Le changement de l'un n'était jamais envoyé : les sacs restaient différents | Les deux sacs sont égaux. Même règle pour les plats cuisinés |
| Un joueur meurt : son épée et son bouclier tombent | Copiés chez l'autre, et rendus au mort par sa sauvegarde | Plus partagés |
| Paquet de flèches pris à deux | Rien n'était rendu | Rendu ; **non rejoué en jeu** |
| Deux objets à rendre pendant qu'un menu est ouvert | Un seul était rendu | Les deux ; test automatique, **non rejoué en jeu** |

## Mesures

| Essai | Joueurs | Résultat |
|---|---|---|
| 40 rafales de gains et de pertes de pommes, correctif coupé (`SAVAGEWIND_COOP_INVFLUSH=0`) | 2 | 65 et 64 au lieu de 68 |
| Même suite, correctif actif | 2 | 68 et 68 |
| Même essai, pertes | 3 | 86, 86 et 86 (attendu 86) |
| Champignon, sac commun, pertes | 3 | +1 au total, trois fois sur trois |
| Pomme sur sa branche, sac commun, pertes | 3 | +1 au total, quatre fois sur quatre ; un dernier ajustement fait ensuite a été rejoué à deux seulement |
| Même pomme au sol, sac commun | 2 | +1 au total |
| Deux pommes **différentes** au même instant | 2 | +2 au total, deux fois sur deux |
| Poisson posé par la carte, sac commun | 2 et 3 | +1 au total, huit fois sur huit, puis quatre sur quatre à trois avec la version finale. Un premier essai avait compté deux fois le premier poisson de sa sorte : sa fenêtre « nouvel objet » le laissait vivant |
| Trois joueurs utilisent 8 pommes sur 10 au même instant, l'un en trouve 5 | 3 | Avant la règle : 5, 0 et 0. Après : 5, 5 et 5, trois fois sur trois |
| La même chose avec des rubis partagés | 3 | 5, 5 et 5, trois fois sur trois |
| Un Korogu sous sa pierre, sac commun | 3 | Avant : 3 noix pour le groupe. Après : 1 |
| Le même Korogu, mode classique | 3 | Une noix chacun |
| Deux joueurs achètent 5 flèches de feu à 80 rubis, bourse commune de 100 | 2 | 10 flèches et 0 rubis chez les deux : les deux achats passent (voir Limites) |
| 17 plats cuisinés à la fois, sac commun | 2 et 3 | Sacs égaux |
| Coupures de 12 s, 45 s et 2 min | 3 | Reconnexion seule, sacs égaux 4 à 6 s après le retour |
| Mode classique : champignon et deux pommes | 2 | Une chacun |
| Butin unique : champignon et deux pommes | 2 | L'hôte garde, l'invité rend |
| Coopération libre : champignon | 2 | Un chacun |
| Mort près des Gardiens | 2 | L'épée tombe deux fois, jamais annoncée ; le sac du mort est identique après le rechargement |

Tests automatiques : 68 sur 68. Les nouveaux (`tests/test_seamless_race.c`, `tests/test_coop_share_idempotency.c`) échouent avec l'ancienne règle des sacs. Trois relectures indépendantes ont trouvé des défauts dans les premières versions de ces correctifs ; ils sont corrigés.

## Limites

- Deux joueurs qui dépensent au même instant plus que la bourse commune : les deux achats passent, la bourse tombe à 0.
- Le même objet ramassé par deux joueurs pendant une coupure de plus de 10 s : chacun le garde.
- Une scène de quête vécue ensemble donne sa récompense à chacun ; un sac commun les additionne. Les armures et les emblèmes ne sont comptés qu'une fois.
- Une armure tirée d'un coffre et déjà portée n'est pas reprise dans ce cas rare.
- Un ancien partenaire qui n'a pas cette version ne rend rien : il faut la même version chez tous.
