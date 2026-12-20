# PROGRESS — BOTW Seamless Coop natif

Journal des étapes, de la plus récente à la plus ancienne. Le détail des niveaux se trouve dans `docs/MATRICE_VALIDATION.md`.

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
