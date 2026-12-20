# Phases 2 et 3 — lancement solo et instances locales (20 décembre 2026)

## Machine et logiciels
- CPU AMD Ryzen 5 5600X (6 cœurs, 12 threads), GPU NVIDIA GeForce RTX 3070 8 Go (pas Ti), 32 Go de RAM, Windows 11 Pro, pilote 32.0.16.2147.
- Savage Wind 0.7.1-beta.1 (archive officielle) ; `swgame.dll` construit depuis le dump 1.9.0 de Dorian (id `82b4531e3d8307d8`, statut Ready, DLC prêt).
- Savage Wind Co-op 0.6.9.5 compilé depuis ce dépôt (protocole 128), sans modification du code.
- Fenêtre 1280×720, plafond 60 FPS par défaut (`SAVAGEWIND_FPS_CAP`), API Vulkan.

## Outils de test utilisés
Ces outils de développement de Savage Wind ont été utilisés. Ils sont documentés ici, comme l'exige le projet.
- `SAVAGEWIND_TEST_WARP=plateau` : place Link sur le Plateau du Prélude au chargement (-1041.6, 250.2, 1812.1, MainField/D-6). La position est modifiée dans la copie chargée de la sauvegarde, et une copie de sauvegarde distincte est utilisée pour chaque instance.
- `SAVAGEWIND_INPUT=900:A:8,1400:A:8,1900:A:8` : trois appuis sur A pour passer l'écran titre et charger la partie. Le clavier et la manette sont ignorés pendant ces essais.
- `SAVAGEWIND_WINDOW_SHOT_AT=3000,6000,9000` : captures de la fenêtre aux images 3000, 6000 et 9000.
- `SAVAGEWIND_COOP_PORT`, `_PEER=127.0.0.1:47000`, `_CODE`, `_NAME` : session coop en boucle locale, sans menu.
- Scripts : [`tools/seamless/run_solo.ps1`](../../tools/seamless/run_solo.ps1) et [`tools/seamless/run_multi.ps1`](../../tools/seamless/run_multi.ps1). Ils mesurent toutes les 2 s le CPU et la RAM de chaque processus, ainsi que l'occupation du GPU et la VRAM totale (`nvidia-smi`).

Personne ne joue pendant ces essais. Link reste immobile dans l'herbe du Plateau. Les mesures décrivent donc une scène calme, pas un combat ni une course à cheval.

## Limites des mesures
- Le journal Vulkan de Savage Wind donne, toutes les 2 s, la moyenne de FPS et le pire temps d'image. Le « 1 % low » n'est pas calculable sans un relevé image par image. La colonne « pire temps d'image » donne la médiane et le pire de ces maxima sur 2 s.
- La VRAM est celle de tout le GPU, bureau compris. Elle était de 1 860 Mo avant le lancement.
- Le CPU est exprimé en pourcentage des 12 threads.
- Le débit réseau n'est pas encore mesuré. Le journal ne donne que des nombres de paquets.

## Phase 2 — lancement solo
1. **Lanceur coop** (`Savage Wind Co-op.exe`) : la préparation de la surcouche a réussi et le jeu a démarré. L'écran titre est apparu en 12,9 s, à 60 FPS stables.
2. **Session scriptée** `runs/solo1` (240 s) : écran titre en 7,4 s. Le journal indique « [warp] Link starts at -1041.6, 250.2, 1812.1 ». Le monde est affiché à partir de t ≈ 64 s, avec environ 4 700 appels de dessin par image.

| Mesure (monde, t ≥ 64 s, 89 relevés) | Valeur |
|---|---|
| FPS moyen | 59,97 (compteur d'images : 59,99) |
| FPS minimal sur 2 s | 58,2 |
| Pire temps d'image par 2 s | médiane 18 ms, pire 94 ms ; 5 relevés sur 89 au-delà de 20 ms |
| CPU du processus | 17,8 % en moyenne, 22,2 % au maximum (≈ 2,1 threads) |
| RAM | 4,86 Go en mémoire vive, 6,25 Go en mémoire privée |
| GPU | 16,8 % en moyenne |
| VRAM totale | 3,11 Go, soit environ 1,25 Go pour le jeu |

## Phase 3 — instances locales en coop

### 2 instances (`runs/duo1`, 300 s)
- L'hôte a ouvert le port UDP 47000. L'invité l'a rejoint par 127.0.0.1. Le journal indique « player 1 joined », « 2 players connected (mask 03) » et « session: protocol 128 … world shared with every player ».
- L'invité a reçu les réglages de l'hôte : cinématiques partagées activées, progression, inventaire et rubis partagés désactivés par défaut.
- Paquets d'état : 5 154 envoyés et 5 137 reçus côté hôte, 0 mauvais code de salle, 0 paquet de relais perdu, ping de 0 ms.
- UPnP : aucun routeur n'a répondu, ce qui est normal en boucle locale.
- Captures : [hôte](2026-12-20_phase3-duo-host.png) et [invité](2026-12-20_phase3-duo-guest.png). Chaque fenêtre est dans le monde et affiche l'étiquette de nom de l'autre joueur (« Test1 » chez l'hôte, « Test0 » chez l'invité) au-dessus de Link. Les deux Link sont apparus au même point. L'avatar du partenaire se superpose donc au Link local et ne se distingue pas sur l'image.

| 2 instances (t ≥ 90 s) | Hôte | Invité |
|---|---|---|
| FPS moyen / minimal sur 2 s | 59,74 / 55,6 | 59,72 / 52,7 |
| Pire temps d'image (médiane / pire) | 18 / 190 ms | 18 / 193 ms |
| CPU | 17,8 % | 18,6 % |
| Mémoire privée | 6,43 Go | 6,48 Go |
| GPU / VRAM totale | 37,6 % / 4,55 Go | (même GPU) |

### 3 instances (`runs/trio1`, 300 s)
- L'hôte et les deux invités sont connectés (« 3 players connected (mask 07) »). L'hôte relaie les deux autres. Côté hôte : 5 148 paquets envoyés, 10 285 reçus, 0 perte.

| 3 instances (t ≥ 90 s) | p0 (hôte) | p1 | p2 (fenêtre au premier plan) |
|---|---|---|---|
| FPS moyen / minimal sur 2 s | 51,5 / 36,0 | 51,1 / 32,5 | 59,9 / 55,5 |
| Pire temps d'image (médiane / pire) | 36 / 235 ms | 36 / 249 ms | 18 / 177 ms |
| CPU | 15,3 % | 15,1 % | 17,6 % |
| Mémoire privée | 6,45 Go | 6,45 Go | 6,49 Go |
| GPU / VRAM totale | 45,3 % / 5,86 Go | | |

### 4 instances : pas lancées
Chaque instance réserve environ 6,5 Go de mémoire privée. Quatre instances demanderaient environ 26 Go sur 32 Go, ce qui risque de saturer la machine. Ce test reste à faire, avec une fenêtre plus petite ou un réglage de mémoire réduit.

## Conclusions
- Savage Wind Co-op tourne sans modification sur cette machine. En solo, dans une scène calme, il tient 60 FPS sur la RTX 3070.
- Chaque instance supplémentaire coûte environ 2 threads CPU, 6,5 Go de RAM, 1,3 Go de VRAM et 10 à 15 points de GPU.
- À 3 instances sur un seul PC, les fenêtres en arrière-plan tombent à environ 51 FPS. Cette limite tient à l'essai sur une seule machine : en jeu réel, chaque joueur a son PC.
- Ce qui est montré : la connexion, l'échange d'état continu (environ 17 paquets par seconde et par sens, chargement compris) et l'étiquette du partenaire.
- Pas encore montré en jeu : ennemis partagés, objets, heure, météo, combat, écran partagé. Ce sont les essais suivants de la phase 3.
