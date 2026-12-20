# PROGRESS — BOTW Seamless Coop natif

Journal des étapes, de la plus récente à la plus ancienne. Le détail des niveaux se trouve dans `docs/MATRICE_VALIDATION.md`.

## 2026-12-20 — Phase 4 : progression collective (G1, G2, G3)
- Nouveau module `runtime/coop/seamless_progress.inc`, avec `seamless_journal.h` et `seamless_steps.inc`. Il ajoute :
  - un journal persistant des étapes et des drapeaux de quête, avec leurs objets ;
  - le rattrapage à l'arrivée et à la reconnexion ;
  - les étapes collectives du projet Switch (Rudania, Medoh, Naboris) ;
  - le retrait de l'objet remis chez tous ;
  - le rétablissement après le chargement d'une sauvegarde plus ancienne ;
  - la progression à toute distance.
- Changements dans le code upstream : 10 lignes d'accroche marquées « Seamless » (`gate.inc`, `enemies_frame.inc`, `coop.c`).
- Protocole du fork : 241. Mises à jour du lanceur : releases de BOTW-COOP-PC.
- Tests : 30/30 automatiques (`tools/seamless/run_tests.ps1`).
- Exemple du casque du Tonnerre validé en jeu natif avec les vraies sauvegardes Switch de Dorian :
  - J2 reçoit l'étape (7 drapeaux, pas de casque) ;
  - le casque quitte l'inventaire de J1 après la remise de J2 ;
  - rechargement et reconnexion corrects.
- Un défaut trouvé en essai a été corrigé : une course entre le rattrapage et le contrôle de rechargement.
- Preuve : [casque](docs/evidence/2026-12-20_seamless-progression-casque.md).

## 2026-12-20 — Phases 2 et 3 : premier lancement et instances locales
- Savage Wind 0.7.1-beta.1 est installé à part, avec `swgame.dll` construit depuis le dump 1.9.0 de Dorian (statut Ready, DLC prêt).
- Le lanceur coop prépare la surcouche et lance le jeu : écran titre en 12,9 s.
- Solo, avec entrée scriptée et téléportation de test sur le Plateau : 59,97 FPS de moyenne, environ 2 threads CPU, 6,3 Go de RAM, environ 1,25 Go de VRAM.
- 2 instances en boucle locale :
  - Hôte et invité connectés, protocole 128, aucune perte.
  - Chaque fenêtre affiche l'étiquette de l'autre joueur.
  - Environ 59,7 FPS pour chacune.
- 3 instances :
  - Connexion et relais par l'hôte confirmés.
  - Environ 51 FPS pour les fenêtres en arrière-plan.
  - 4 instances pas lancées : environ 26 Go de RAM nécessaires.
- Scripts : `tools/seamless/run_solo.ps1`, `run_multi.ps1`. Preuve : [phases 2–3](docs/evidence/2026-12-20_phase2-3-lancement-et-instances-locales.md).
- Reste en phase 3 : avatar visible à distance, ennemis, objets, heure et météo partagés, écran partagé, débit réseau.

## 2026-12-20 — Phase 2 : base compilée et tests automatiques réussis
- Savage Wind Co-op 0.6.9.5 (protocole 128) compile sans modification sur ce PC (MSYS2 UCRT64, clang).
- Tests automatiques :
  - `test_coop_net` : les 20 modes passent, y compris 5 qui ne sont pas dans la CI upstream.
  - Les 9 tests ciblés passent aussi.
- Preuve : [phase 2](docs/evidence/2026-12-20_phase2-compilation-tests.log).
- En cours :
  - Installation séparée de Savage Wind 0.7.1-beta.1 (`../sw071`). `swgame.dll` est en recompilation à partir du dump 1.9.0 de Dorian ; son installation 0.4.1 n'est pas touchée.
  - Puis premier lancement.

## 2026-12-20 — Phase 1 : audit
- Clone de Savage Wind Co-op (`-c core.autocrlf=false`) sur la branche `seamless-native`, remote `upstream` en lecture seule.
- Audit des deux projets : [MIGRATION_AUDIT.md](MIGRATION_AUDIT.md). Plan : [MIGRATION_PLAN.md](MIGRATION_PLAN.md).
- Conclusions :
  - Licence MIT, aucun obstacle juridique.
  - Même exécutable Switch 1.9.0 que notre mod, donc adresses et décalages comparables.
  - Ce qui manque surtout : rattrapage des quêtes, objets de quête, échanges durables, identité persistante, fin des créatures et fin du jeu. Ce sont exactement les apports du projet Switch.
- Projet Switch BOTW-COOP-mod préservé : branches `main` et `feature/multiplayer-4` intactes. Naboris est en pause à 4 terminaux sur 5.
