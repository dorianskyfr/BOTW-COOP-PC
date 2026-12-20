# Audit (lecture seule) — Savage Wind Co-op 0.6.9.5 : réseau et multijoueur

Source : sous-agent natif (Explore/Sonnet), 2026-12-20. Les références `fichier:ligne` renvoient au commit f3823dd. Aucun test n'a été exécuté.

## Transport
- Topologie en étoile : un hôte qui fait autorité et jusqu'à 7 invités. L'hôte relaie tout, les invités ne communiquent pas entre eux (`coop_net.h:440-445`, `coop_net.c:3935-3944`).
- Un seul socket UDP IPv4, port 47000 par défaut. Pas d'IPv6.
- 11 types de datagrammes, chacun d'une taille distincte, ce qui sert à les aiguiller à la réception. Les paquets de plus de 1160 o sont découpés automatiquement selon le MTU.
- Version de protocole `COOP_VERSION` = 128 (`coop_net.c:45`). Elle doit correspondre exactement, sans négociation.
- Authentification :
  - Étiquette SipHash-2-4 de 8 o, dont la clé est dérivée du code de salle (2^20 itérations).
  - Code auto de 8 caractères base32, soit 40 bits.
  - Ce mécanisme ne chiffre rien et ne protège pas contre le rejeu ; l'auteur le documente (`coop_net.c:556`).
  - Défi sans état (cookie SipHash) contre l'usurpation d'adresse source à l'arrivée d'un invité.
- Validation : un validateur `*_ok` par type (nombres finis, bornes, énumérations, octets de bourrage à zéro). Les paquets doivent porter la bonne session et le bon écho ; le numéro de séquence le plus récent l'emporte.

## Joueurs
- 8 joueurs au maximum. Le 9e est refusé (`coop_net.c:3076`).
- MULTIWORLD (activé par défaut) : tous les invités partagent le monde de l'hôte. Le premier invité est le « partenaire du monde ».
- Un joueur est considéré connecté s'il s'est manifesté dans les 5 dernières secondes. Il est oublié au bout de 30 s, et seuls les emplacements non partenaires sont libérés.
- Reconnexion :
  - Même adresse avec une nouvelle session : même identifiant, les données du monde sont remises à zéro.
  - Changement d'adresse NAT : l'emplacement est migré.
  - Quitter puis rejoindre sans relancer le jeu est pris en charge.
- Aucune identité persistante : seulement une session aléatoire par démarrage et un emplacement. Au-delà de 30 s, l'identifiant peut changer.
- Pas de migration d'hôte : si l'hôte part, la session est finie.
- Aucun état par joueur n'est conservé chez l'hôte pour une reconnexion ultérieure. La progression ne passe que par les options HOSTSAVE et inventaire / progression partagés.

## Fiabilité et débits
- 20 Hz pour l'état, les ennemis, les objets et l'arbre d'animation. Débit réduit pour les invités éloignés ; faune à 5 Hz ; voix en trames de 20 ms.
- Événements critiques : file fiable et ordonnée de 128 par lien, ACK cumulatif, 8 événements non confirmés renvoyés dans chaque paquet. Pas de SACK, de minuteur ni de contrôle de congestion.
- Un événement relayé est perdu si la file de la cible est pleine.
- Lissage exponentiel des avatars (k = dt × 12), avec anticipation verticale sur les ascenseurs. Pas de prédiction pour les ennemis et les objets.
- Aucun chiffre de bande passante documenté. Ordre de grandeur pour l'état seul : environ 29 Ko/s par émetteur avant le relais.

## NAT
- UPnP (Windows) : ouverture du port sur la box, renouvellement du bail, nettoyage à l'arrêt.
- CGNAT : seulement détecté (100.64/10), avec le message « laisse un ami héberger ».
- Pas de STUN, de perçage NAT, de PCP ni de serveur relais.
- Steam : SteamNetworkingMessages via l'App ID 480 (Spacewar). Les deux joueurs doivent être amis sur Steam, et `steam_api64.dll` n'est pas fourni.

## Communication et HUD
- Voix de proximité Opus : désactivée par défaut, push-to-talk ou micro ouvert, portée 15, 30 ou 60 m ou illimitée, spatialisée.
- **Pas de chat textuel.**
- Pings :
  - Un ping par joueur, valable 30 s : épingle dans le monde avec le nom et la distance.
  - Flèches des partenaires sur la carte.
  - Marqueurs partagés selon un réglage.
  - Téléportation vers un partenaire.
- Étiquettes de nom et panneau de groupe (cœurs et endurance des partenaires).
- Pas d'expulsion ni de bannissement (non vérifié).

## Tests
- `tests/test_coop_net.c` inclut directement `coop_net.c` et fonctionne en loopback UDP, sans fichiers du jeu. Il compte une vingtaine de modes.
- Sur `windows-latest` (MSYS2 + clang), la CI exécute 15 modes ainsi que les tests guardian, downed, multi, beast, yiga_reload, shrine_korok, share_idempotency et orbcatch.
- Les modes `names`, `rejoin`, `utf8` et `multi-dish` existent mais ne sont pas dans la boucle de la CI.
- Aucun test multi-processus, multi-PC, Steam, de charge à 8 joueurs ou de bande passante.

## Manques par rapport à notre objectif
1. Reconnexion sans perte de progression : identité persistante et état par joueur conservé chez l'hôte (voir le journal et les étapes collectives du projet Switch).
2. Migration d'hôte : absente.
3. Chat textuel : absent.
4. Mot de passe : code de salle de 40 bits, sans échange de clé ni chiffrement.
5. Fiabilité : pas de minuteur de renvoi, file limitée à 128, événements relayés perdus quand la file est pleine.
6. Aucune mesure de bande passante ni de CPU ; aucun test de charge à 4 et 8 joueurs.
7. CGNAT de l'hôte : nécessite Steam ou un VPN.
