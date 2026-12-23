# Serveur de rendez-vous (mainteneur)

Il met les lanceurs en relation. Si aucun chemin direct n'existe, il relaie des paquets déjà chiffrés. Il n'écrit aucun fichier de données. Adresse : `votre-serveur`.

## Ports
- UDP 47800 : à ouvrir vers Internet (IPv4). Le script ne touche pas au pare-feu.
- TCP 47801, sur la boucle locale : page de santé, locale seulement.

## Installer ou mettre à jour
Mettez dans un même dossier `install.sh`, `seamless-rendezvous.service` et le programme `seamless-rendezvous`. Puis, en root :

    ./install.sh install

Le script installe dans `/opt/seamless-rendezvous` et crée un service systemd. Si la nouvelle version ne répond pas, il remet la précédente. S'il n'y avait pas de version précédente, il désactive le service.

## Autres commandes

    ./install.sh rollback
    ./install.sh status
    ./install.sh uninstall

- `rollback` revient à la version précédente. Le fichier du service n'est pas restauré par cette commande.
- `status` montre l'état, la mémoire, le temps processeur et les redémarrages.
- `uninstall` supprime le service et tout le dossier, y compris `settings.env`.

## Santé

    curl http://localhost:47801/

Réponse JSON : `ok`, `version`, `uptime_s`, `relay`, `sessions`, `pairs`, `created`, `introduced`, `relayed_packets`, `relayed_bytes`, `refused`.

## Journaux

    journalctl -u seamless-rendezvous

Une ligne de chiffres par heure. Aucune adresse n'est écrite par le serveur.

## Réglages
Fichier facultatif `/opt/seamless-rendezvous/settings.env`, puis `systemctl restart seamless-rendezvous`.

| Variable | Défaut |
|---|---|
| RENDEZVOUS_BIND | toutes les interfaces IPv4, port 47800 |
| RENDEZVOUS_HEALTH | boucle locale, port 47801 (`off` pour couper) |
| RENDEZVOUS_RELAY | 1 (0 coupe le relais) |
| RENDEZVOUS_MAX_SESSIONS | 200 |
| RENDEZVOUS_MAX_PEERS | 16 invités par session |
| RENDEZVOUS_PAIR_KBPS | 400 (kilo-octets par seconde, par paire) |
| RENDEZVOUS_TOTAL_KBPS | 4000 (kilo-octets par seconde, au total) |

Avec ce script, ne changez pas et ne coupez pas la page de santé : il s'en sert pour vérifier l'installation.

## Limites du service
Une session non rafraîchie est oubliée après 60 secondes. systemd limite le service à 64 Mo de mémoire, 25 % d'un processeur et 16 tâches. Il tourne avec un utilisateur temporaire sans droits.