# Bêta privée 0.9.0-beta.2

## Installer et jouer
1. Avoir Savage Wind déjà installé et préparé avec sa propre copie du jeu. Le mod n'en contient aucun fichier.
2. Décompresser l'archive portable, ou lancer `BOTW-Seamless-Coop-Setup.exe`, puis ouvrir `BOTW-Seamless-Coop.exe`.
3. **Paramètres** : vérifier le dossier Savage Wind trouvé (bouton « Parcourir » pour en choisir un autre).
4. **Accueil → JOUER** : installe le mod dans un dossier à part, le prépare (une à plusieurs minutes la première fois) et lance le jeu.

Windows peut afficher un avertissement SmartScreen, car le programme n'est pas signé par un éditeur connu. Vérifier l'empreinte dans `SHA256SUMS.txt`, puis « Informations complémentaires → Exécuter quand même ». Ne désactivez aucune protection.

## Héberger et rejoindre
- **Hôte** : page Multijoueur, « Héberger », nombre de joueurs, puis envoyer le code de session à ses amis. Le code contient l'adresse et le mot de passe.
- **Invité** : « Rejoindre », coller le code, « Tester », puis « JOUER ».
- Même réseau ou VPN : rien à ouvrir. Par internet, la box de l'hôte doit laisser entrer le port UDP choisi ; c'est impossible chez certains opérateurs (CGNAT).
- Tous les joueurs doivent avoir la même version.

## Mettre à jour et restaurer
- Une nouvelle archive : fermer le jeu, ouvrir le nouveau lanceur. Il annonce la version et l'installe après accord.
- **Maintenance** : vérifier, réparer, revenir à la version précédente, copier ou restaurer le profil, créer un rapport de bug.
- Le profil est copié avant chaque installation.

## Ce qui est validé
Tout a été joué **sur un seul PC, avec deux copies du jeu, en partie par des outils de pilotage**. Détail par fonction : [matrice](MATRICE_VALIDATION.md).

| Contenu | État |
|---|---|
| Ruta, Medoh, Rudania : Fléau, libération, récompenses pour chacun | joué à deux |
| Ganon, Bête du Fléau, fin, générique, sauvegarde étoilée | joué à deux |
| Naboris | non terminé : le dernier terminal, l'Ombre de foudre et la libération n'ont pas été joués sur PC |
| Lune de sang commune, voix de Zelda à distance | joué à deux et trois |
| Invitations aux combats | joué à deux |
| Lanceur : installer, mettre à jour, réparer, jouer, fermer | essayé avec les vrais boutons |

## Limites connues
- Pas encore essayé : deux PC réels, LAN, VPN, internet, 4 à 8 joueurs, Windows 10, PC sans outils de développement.
- Un joueur qui recharge en phase 2 de l'Ombre de feu ne retrouve pas l'état de son bouclier.
- Les dons d'objets sont désactivés ([pourquoi](evidence/2026-12-22_g6-dons.md)).
- Lune de sang : retour des ennemis et des coffres pas encore contrôlé.
