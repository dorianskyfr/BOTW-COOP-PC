# Points de reprise pour les essais natifs

Les essais en jeu partent de sauvegardes réelles, copiées dans le dossier de chaque instance par `tools/seamless/run_multi.ps1 -Saves "a.sav;b.sav"`. Les originaux ne sont jamais modifiés. **Aucune sauvegarde n'est publiée dans ce dépôt** : elles restent sur le PC de Dorian.

Le format est le même entre le projet Switch (BOTW 1.9.0) et Savage Wind (1 027 248 octets, `game_data.sav`). Les sauvegardes du projet Switch servent donc directement.

| Nom | Fichier (projet Switch, `build/backups/`) | État | Utilisé par |
|---|---|---|---|
| nab2-riju (J1, J2) | `nab2-riju/j1_coop1.sav`, `j2_coop1.sav` | Les deux joueurs ont parlé à Riju (`Electric_Relic_Activated`) | Casque : J2 qui reçoit |
| nab3-kohga-debut (J1) | `nab3-kohga-debut/j1_coop1.sav` | Début du combat contre Kohga | (combat en natif, à faire) |
| nab11-casque (J1) | `nab11-casque/j1_coop3.sav` | Kohga battu à la main, coffre du casque ouvert, casque dans l'inventaire | Casque : J1 |
| nab13-j2-remise (J2) | `nab13-j2-remise/j2_coop0.sav` | J2 a remis le casque à Riju (joué à la main sur Switch) | Casque : propagation de la remise |
| nab16-naboris-entree (J1, J2) | `nab16-naboris-entree/*.sav` | Assaut extérieur gagné, entrée commune faite | Terminaux de Naboris (à faire) |
| nab17-3terminaux | `nab17-3terminaux/` | 4 terminaux sur 5 | Terminal de la tête (à faire) |

Commande type :

```powershell
$b = "<projet Switch>\build\backups"
tools\seamless\run_multi.ps1 -Name nab-helm1 -Count 2 -Warp "" -Saves "$b\nab11-casque\j1_coop3.sav;$b\nab2-riju\j2_coop1.sav"
```

Chaque instance garde son journal dans `runs/<nom>/p<i>/seamless/journal.tsv`. `-Keep` réutilise le dossier tel quel, pour un essai de rechargement. `-RestartAt 110 -RestartWho 1` coupe puis relance un joueur, pour un essai de reconnexion.
