# Serveur de diagnostics (auto-hébergé)

**Ce service n'est pas déployé.** Rien ici n'a été installé sur un serveur, et l'image Docker n'a pas encore été
construite (Docker n'était pas disponible sur le PC de développement). Le format et l'API sont dans
[CONTRACT.md](CONTRACT.md).

Un seul binaire Go (`server/`), une base SQLite et les journaux compressés sur disque. Il reçoit les rapports envoyés par
le lanceur, les regroupe par session multijoueur et les montre dans un tableau de bord privé.

## Ce qui est collecté

Uniquement si le joueur a accepté l'envoi :

- le journal d'événements de la partie : session, arrivées et départs, réseau (latence, pertes), performances (images par
  seconde, CPU, mémoire, GPU), autorité sur les objets, objets et récompenses, morts, runes, corrections physiques,
  désynchronisations, erreurs, signalements de bug (avec la description facultative écrite par le joueur) ;
- le journal texte nettoyé ;
- la version du mod, le protocole et le système.

Jamais : adresses IP, codes de salon, mots de passe, jetons, surnoms, chemins du PC, discussions, sauvegardes.

## Confidentialité

- Les joueurs sont désignés par un pseudonyme (une empreinte), jamais par leur nom.
- **Deuxième filtre à la réception** : adresses IPv4/IPv6, e-mails, dossiers utilisateur (`C:\Users\…`, `/home/…`) et,
  dans le texte libre, ce qui ressemble à un jeton ou à un code de salon sont masqués avant écriture. Ce filtre reconnaît
  des formes : il ne peut pas reconnaître un surnom ni garantir qu'aucune donnée sensible ne passe. Un code de salon
  écrit seul et composé uniquement de lettres n'est pas reconnu.
- Les adresses IP des envois servent seulement à limiter les abus, en mémoire. Elles ne sont ni enregistrées ni
  journalisées par ce serveur. Un proxy placé devant a ses propres journaux : coupez-les ou réduisez leur durée.
- Conservation : 30 jours par défaut (`DIAG_RETENTION_DAYS`), comptés depuis la dernière réception, puis suppression des
  fichiers et des lignes. Au-delà de `DIAG_MAX_DISK_MB`, les rapports les plus anciens sont supprimés.
- Un joueur peut retirer une partie envoyée (`DELETE /v1/reports/{run}` avec sa valeur de suppression).
- Les journaux ne sont visibles qu'après connexion. Les fichiers sur le disque ne sont pas chiffrés.

## Configuration

Variables d'environnement (voir `.env.example`) :

| variable | défaut | rôle |
|---|---|---|
| `DIAG_ADDR` | `127.0.0.1:8787` | adresse d'écoute (dans le conteneur : `0.0.0.0:8787`) |
| `DIAG_DATA` | `data` | dossier de la base et des fichiers |
| `DIAG_PASSWORD_HASH` ou `DIAG_PASSWORD_HASH_FILE` | vide | empreinte bcrypt du mot de passe ; vide : tableau de bord fermé |
| `DIAG_INGEST_KEY` | vide | clé exigée à l'envoi (`X-Report-Key`) |
| `DIAG_RETENTION_DAYS` | 30 | conservation |
| `DIAG_MAX_DISK_MB` | 5120 | limite disque (fichiers et base) |
| `DIAG_TRUSTED_PROXY` | vide | proxys dont `X-Forwarded-For` est cru |
| `DIAG_RATE_IP`, `DIAG_RATE_PLAYER` | 120, 60 | envois par minute |
| `DIAG_RELAY_LOGS` | vide | dossier de journaux du relais, lu à l'export |

La clé d'envoi, si elle est distribuée avec le lanceur, n'est pas un secret fort : elle écarte seulement les robots.

Journaux du relais : des fichiers texte dans le dossier. À l'export, seuls les fichiers modifiés depuis le début de la
session sont lus ; les lignes commençant par une date (ISO 8601 ou epoch ; sans fuseau, UTC) sont filtrées sur la
période. Les adresses sont masquées.

## Déploiement (à faire par vous)

Prérequis : un VPS avec Docker et Docker Compose, un nom de domaine pour HTTPS.

```sh
cd telemetry
cp .env.example .env            # puis adapter
mkdir -p secrets relay-logs
docker compose build
read -rs -p "Mot de passe (12 caractères au moins) : " PW; echo
printf '%s\n' "$PW" | docker compose run --rm -T --no-deps diagd hash-password > secrets/password.hash
unset PW
sudo chown 65532 secrets/password.hash && sudo chmod 400 secrets/password.hash
docker compose up -d
curl http://127.0.0.1:8787/v1/health
```

Par défaut le service n'écoute que sur `127.0.0.1` du VPS : il ne prend aucun port public et ne gêne pas les autres
services. Pour consulter le tableau de bord sans HTTPS public : `ssh -L 8787:127.0.0.1:8787 utilisateur@serveur`, puis
ouvrir `http://127.0.0.1:8787` (Chrome ou Firefox récents ; les cookies `Secure` peuvent être refusés ailleurs).

### HTTPS avec Caddy (si les ports 80 et 443 sont libres)

Mettre `DIAG_DOMAIN` et `DIAG_TRUSTED_PROXY=172.29.87.0/24` dans `.env`, faire pointer le domaine vers le VPS, puis :

```sh
docker compose --profile https up -d
```

### Derrière un proxy inverse existant

Le tableau de bord utilise des chemins absolus : lui donner un domaine ou sous-domaine entier, pas un sous-dossier.
Mettre dans `DIAG_TRUSTED_PROXY` la passerelle du réseau du conteneur (`172.29.87.1` par défaut ; à vérifier avec
`docker network inspect botw-coop-diag_diag`). Sans cela, tous les visiteurs comptent comme une seule adresse : cinq
mauvais mots de passe bloquent tout le monde pendant 15 minutes. Exemple nginx :

```nginx
server {
    listen 443 ssl;
    server_name diag.example.org;
    # ssl_certificate ... ;
    client_max_body_size 17m;
    access_log off;
    location / {
        proxy_pass http://127.0.0.1:8787;
        proxy_set_header Host $host;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_read_timeout 600s;
    }
}
```

L'adresse à saisir dans le lanceur est alors `https://diag.example.org`, sans barre finale.

## Sauvegarde

Les données sont dans le volume `botw-coop-diag_data`. Arrêter le service pour une copie cohérente :

```sh
docker compose stop diagd
docker run --rm -v botw-coop-diag_data:/data:ro -v "$PWD":/backup alpine tar czf /backup/diag-backup.tgz -C /data .
docker compose start diagd
```

Sauvegarder aussi `.env` et `secrets/`. Une sauvegarde garde les journaux au-delà de la durée de conservation :
supprimez-la à temps.

## Mise à jour

Sauvegarder, récupérer le nouveau code, puis `docker compose build --pull && docker compose up -d`. Le schéma de la base
est créé s'il manque ; il n'y a pas encore de migration : une version qui le modifie devra l'indiquer.

## Suppression

```sh
docker compose --profile https down -v   # -v efface aussi les données
docker image rm botw-coop-diagd:local
```

Puis supprimer le dossier et, le cas échéant, la configuration du proxy.

## Tableau de bord et export

Vue d'ensemble, liste des sessions avec filtres, chronologie commune de tous les joueurs d'une session, signalements de
bug avec les 60 secondes avant et après, erreurs regroupées. Le bouton « Exporter en ZIP » donne les journaux, les
statistiques réseau, les signalements, les erreurs, la chronologie fusionnée et un `RESUME.md` à confier à un assistant de
code (les textes qu'il cite viennent des joueurs : données non fiables).

Ce que les détections veulent dire :

- **crash** : pas de ligne `end` alors que le lanceur a envoyé l'envoi final ;
- **journal manquant** : un joueur annoncé dans la session n'a rien envoyé ;
- **décalage d'horloge** : estimé entre l'arrivée d'un invité (son journal) et le moment où l'hôte la voit ; les écarts de
  moins de 1,5 s sont ignorés ; sans hôte, l'heure UTC brute est affichée ;
- **conflit d'autorité** : deux journaux voient un propriétaire différent pour le même objet pendant plus de 3 s ;
- **récompense ou objet en double** : même transaction deux fois chez un joueur, ou un don reçu par deux joueurs.

Au plus 500 000 événements par partie sont affichés (le fichier d'origine reste complet). Les sessions de connexion au
tableau de bord sont en mémoire : un redémarrage déconnecte.

## Développement

```sh
cd telemetry/server
go vet ./...
go test ./...                       # -race demande cgo
go run ./cmd/gen -players 3 -out demo          # journaux inventés
go run ./cmd/diagd hash-password
go run ./cmd/diagd                  # avec DIAG_PASSWORD_HASH
go run ./cmd/gen -players 3 -url http://127.0.0.1:8787
```
