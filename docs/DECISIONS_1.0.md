# Décisions pour la 1.0

**Décidé par Dorian le 1er janvier 2027** : les trois conseils sont suivis. Pour la 1.0, le départ de l'hôte garde le comportement actuel, le relais reste tel quel et les cadeaux restent coupés. La reprise par un invité (1.A) est repoussée après la 1.0.

Les durées sont des estimations tirées du temps passé sur la rc.4.5 et la rc.4.6.

## 1. L'hôte part ou plante (L10)

Aujourd'hui : l'hôte rouvre la même aventure et le jeu de l'invité peut se raccrocher tout seul. Si l'hôte ne revient pas, la partie s'arrête. L'invité garde sa propre sauvegarde et sa copie du journal commun (histoire, quêtes). Il n'a ni les personnages des autres, ni les règles, ni la liste des joueurs admis.

| | A. Reprise propre par un invité | B. Migration en pleine partie |
|---|---|---|
| Ce que voit le joueur | La partie s'arrête. L'invité clique « Reprendre cette aventure chez moi » et donne un nouveau code | Le jeu continue, un invité devient l'hôte |
| Ce qu'il faut faire | Envoyer aux invités une copie de l'aventure pendant la partie, puis un bouton dans le lanceur | Élire un hôte, déplacer la liaison, et confier en direct ennemis, sauvegardes, journal, heure et météo |
| Changements | Lanceur surtout. Protocole du jeu sans doute inchangé | Jeu, lanceur et serveur. Nouveau protocole |
| Risque | Moyen : deux copies de l'aventure si l'ancien hôte rejoue de son côté. Il faut marquer la plus récente et refuser la fusion | Élevé : deux hôtes à la fois pendant une coupure, objets en double, progression perdue |
| Travail | Environ une journée, essais compris | Plusieurs jours, sans garantie |
| Preuve possible ici | Bonne : deux lanceurs sur un PC | Faible : il faut plusieurs foyers et de vraies coupures |

**Conseil : A, et après la 1.0.** C'est une fonction nouvelle et les fonctions sont gelées. Pour la 1.0, garder le comportement actuel et l'écrire clairement dans les limites. B n'est pas conseillée.

Un point de confidentialité avec A : chaque invité recevrait une copie des personnages des autres.

## 2. Joueurs derrière un CGNAT, relais (L11)

Un relais existe déjà dans le serveur de rendez-vous. Il a porté les trois parties réelles connues, avec des paquets chiffrés d'un lanceur à l'autre. Il sert quand aucun chemin direct n'est possible.

Débit mesuré dans le journal de l'hôte, partie de 4 h à deux : environ 20 Ko/s dans chaque sens, 28 Ko/s au plus.

| | Valeur |
|---|---|
| Passage par le relais, pour deux joueurs | environ 40 Ko/s, soit 145 Mo par heure reçus par le serveur et autant envoyés |
| Limite réglée par paire | 400 Ko/s, dix fois le besoin |
| Limite totale réglée | 4 000 Ko/s, soit une centaine de parties à deux en même temps, en théorie |
| Jamais essayé | Plusieurs parties relayées à la fois, plus de deux joueurs par le relais |

| Choix | Pour | Contre |
|---|---|---|
| A. Garder ce relais tel quel | Rien à installer, aucune dépense nouvelle | Un seul serveur : s'il tombe, plus de nouvelle mise en relation, et les parties relayées se coupent |
| B. Ajouter un second serveur de secours | Résiste à une panne | Une location en plus, un serveur de plus à tenir à jour, du travail dans le lanceur |
| C. Couper le relais, VPN conseillé | Aucun trafic à porter | Les joueurs en CGNAT ne jouent plus sans Tailscale ou ZeroTier |

**Conseil : A pour la 1.0.** Avant une large diffusion, vérifier le volume mensuel permis par l'hébergeur. Un essai de charge contre le vrai serveur demande ton accord ; il peut aussi se faire sur une copie locale.

## 3. Cadeaux entre joueurs (L13)

Coupés aujourd'hui.

**Conseil : les laisser coupés pour la 1.0.** Un échange touche les deux sacs et les deux sauvegardes. C'est là qu'une coupure peut doubler ou perdre un objet, et les transactions avec coupure réseau n'ont pas encore été toutes vérifiées. En attendant, poser un objet par terre et le laisser ramasser reste possible.
