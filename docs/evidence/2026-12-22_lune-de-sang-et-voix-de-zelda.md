# Lunes de sang communes et voix de Zelda pour tous (Sprint 8)

Niveau : C, A, **E** (instances locales sur un seul PC, RTX 3070). Aucun essai manuel, LAN ou VPN.

## Ce qui existait déjà

Savage Wind donnait déjà la décision de la Lune de sang à l'hôte (`weather.inc`) : l'invité suit le « jour rouge », son propre calendrier est neutralisé, et sa scène native `Demo011_0` part quand l'hôte commence la sienne. Les cinématiques proches (50 m) étaient aussi partagées (`story.inc`).

## Ajouts et corrections

| Élément | Avant | Maintenant |
|---|---|---|
| Voix de Zelda à la première créature divine (`Demo051_0`) et après les quatre (`Demo050_Common`) — **ZELDACALL** | Rien au-delà de 50 m ; l'appel en sous-flux n'était pas toujours vu | Le joueur qui l'entend envoie un identifiant (4 octets). Les autres jouent l'événement natif sur place, une fois, quand ils sont libres |
| Lune de sang demandée dans la trame où une conversation se termine — **MOONFREE** | La scène de l'invité démarrait puis restait bloquée (`s8-moon1`, J2 téléporté en plein dialogue) | 2 s de liberté exigées ; jamais en pause ni pendant un combat scénarisé |
| Invité absent pendant la Lune — **MOONBACK** | Il reprenait le compteur de l'hôte sans réinitialisation | `moon.txt`, à côté du journal, garde la dernière Lune vécue. Une seule scène est due au retour dans la même session d'hôte |
| Mort loin du partenaire — **REVIVENEAR** | Link était ramené à côté du partenaire, sans limite. À 6,2 km, l'hôte est resté figé (`s8-zelda1`) | Retour près du partenaire seulement si la mort a eu lieu à 150 m au plus |

Aucun son ni texte du jeu ne passe sur le réseau. Chaque fonction a sa variable d'arrêt (`SAVAGEWIND_COOP_<NOM>=0`).

## Essais

| Essai | Sessions | Résultat |
|---|---|---|
| Zelda parle à J1 (déclencheur réel de Naboris, `Demo347_4`), J2 à Elimith, 6,7 km | `s8-zelda2` | J2 l'entend 2 s après l'annonce, sous-titres anglais, position inchangée |
| Lune de sang, deux joueurs éloignés | `s8-zelda2` | Une scène chacun, à moins d'une seconde d'écart dans les enregistrements |
| Trois joueurs : hôte libre, J2 dans un sanctuaire, J3 en conversation | `s8-moon3` | J3 après son dialogue, J2 après sa sortie par l'ascenseur ; une scène chacun |
| J2 fermé brutalement pendant la Lune | `s8-moon4` | Au retour : « missed while we were away (0 -> 1) », une scène |
| Deuxième retour de J2 | `s8-moon4` | Aucune répétition |
| Mort de l'hôte dans le désert, à 6 857 m de J2 | `s8-moon4` | Reste à sa sauvegarde, le jeu continue |

### Les voix sont-elles réellement audibles ?

Chaque instance a enregistré sa sortie sonore. `tools/seamless/pilot/voice_check.py` compare cet enregistrement aux fichiers vocaux du jeu, en local. Une autre langue sert de contrôle.

| Ligne | Joueur (langue) | Sa langue | Autres langues |
|---|---|---|---|
| Créature divine (`Demo051_0`) | J1 (français) | 0,95 | 0,10 |
| | J2 (anglais) | 0,87 | 0,07 |
| Lune de sang (`Demo165_5`, 4 phrases) | J1 (français) | 0,60 à 0,93 | 0,18 au plus |
| | J2 (anglais) | 0,71 à 0,89 | 0,16 au plus |
| Lune de sang (`Demo165_4`, 2 phrases), 3 joueurs | J1 (français) | 0,89 et 0,77 | 0,13 au plus |
| | J2 (anglais) | 0,86 et 0,35 | 0,09 au plus |
| | J3 (allemand) | 0,91 et 0,79 | 0,12 au plus |

La valeur 0,35 est faible mais tombe au bon moment, 5,8 s après la phrase précédente, comme chez les deux autres joueurs.

![Zelda chez J2, à Elimith](zelda-j2-elimith.png)
![Lune de sang chez J2, en anglais](lune-j2-anglais.png)
![Lune de sang chez J3, en allemand](lune-j3-allemand.png)

## Interventions de pilotage

Téléportations de test (Elimith, Naboris, désert), fermeture des bulles d'aide (`free.py`), Lune de sang demandée par `coop bloodmoon` sur l'hôte. Le jeu a joué ses propres scènes. Aucun drapeau, PV ou récompense forcé.

## Pas encore vérifié

- Lune déclenchée par le calendrier naturel à minuit, sans commande.
- Ennemis tués avant et présents après, coffres et butin, absence de duplication.
- Lune pendant un combat scénarisé ou dans une Créature divine.
- Voix après les quatre créatures (`Demo050_Common`) : compilée et testée automatiquement, jamais jouée.
- Première tour (`Demo318_0`) : reste propre à chaque joueur, comme avant.
- Voix pendant Ganon, la Bête du Fléau et la fin ; voix des Prodiges à distance ; DLC.
- Une Lune manquée n'est pas rendue si l'hôte a aussi redémarré, ni si l'invité recharge ensuite une sauvegarde plus ancienne.
- `Find_Impa_Finish` : le jeu ne fait parler Zelda devant une créature que si la quête d'Impa n'est pas finie. Sans ce message chez J1, rien n'est envoyé.
