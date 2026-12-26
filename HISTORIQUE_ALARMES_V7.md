# Historique et acquittement des alarmes – V7

## Fonctions ajoutées
- Historique chargé depuis MySQL au démarrage et après chaque nouvelle alarme.
- Affichage des 100 dernières alarmes avec identifiant, type, texte, date et état d’acquittement.
- Bouton « Acquitter » dans le dashboard Node-RED.
- Enregistrement de l’acquittement et de sa date dans MySQL. Le compte d’acquittement est actuellement `dashboard` (adapter à une authentification réelle avant production).
- Les alarmes restent dans la base après acquittement ; celui-ci ne signifie pas que la cause est résolue.

## Base de données
- Nouvelle installation : importer `base_de_donnees/schema.sql`.
- Base déjà existante : exécuter une seule fois `base_de_donnees/migration_alertes_v7.sql`.

## Vérification
1. Démarrer MySQL et Node-RED, importer `node-red/flows_silo.json`.
2. Vérifier que le widget « Historique des alarmes » affiche les entrées existantes.
3. Générer une alarme via les seuils ou le simulateur MQTT.
4. Vérifier que l’alarme apparaît après insertion SQL.
5. Cliquer sur « Acquitter », puis confirmer `acquittee=1` et `acquittee_le` dans la table `alertes`.
6. Redémarrer Node-RED : l’état doit être conservé grâce à MySQL.

## Limites / sécurité
Le dashboard actuel ne comporte pas d’authentification par utilisateur : l’acquittement est attribué à `dashboard`. Ne pas exposer le dashboard directement sur Internet. L’acquittement est une reconnaissance humaine, pas la suppression ni la résolution automatique d’une alarme.
