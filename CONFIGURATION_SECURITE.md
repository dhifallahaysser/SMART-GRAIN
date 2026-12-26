# Configuration et sécurité – Smart Grain Silo

## Configuration Node-RED sur Windows
Dans le même terminal CMD que Node-RED, depuis la racine du projet :

```cmd
set SILO_MODEL_PATH=%CD%\ia\modele_ia.json
node-red
```

Le nœud de chargement du modèle utilise `$(SILO_MODEL_PATH)`. Contrôler son statut après Deploy. Pour un service Windows, définir la variable dans l'environnement du service, pas uniquement dans une session CMD.

## Avant la mise sous tension
1. Valider le flow et la base sans actionneurs branchés.
2. Vérifier les topics MQTT capteurs, commandes et états.
3. Définir une sécurité matérielle indépendante de Node-RED : arrêt d'urgence, protection moteur et fins de course.
4. Vérifier le comportement en perte Wi-Fi, MQTT, alimentation et capteur.
5. Utiliser un compte MySQL dédié et un broker MQTT authentifié sur tout réseau partagé.
6. Ne pas exposer le port MQTT 1883 ni l'éditeur Node-RED (1880) à Internet.

## Limites de l'IA
Le jeu de données est artificiel / basé sur des règles. Le score du rapport représente une évaluation sur ce dataset, pas une précision terrain. Collecter et valider des données de silo réelles avec un expert avant de s'appuyer sur la classification pour des décisions de sécurité ou de conservation.

## Tests d'acceptation
- Valeurs capteurs cohérentes affichées et enregistrées.
- Absence de valeurs invalides / NaN transmises.
- Alertes de seuil déclenchées et réinitialisées avec hystérésis.
- Commandes manuelles rejetées hors mode manuel.
- Ventilation critique prioritaire sur les modes ordinaires.
- Retour d'état actionneur reçu et affiché.
- Alerte de perte de mesures après le délai configuré.
- Redémarrage broker / Node-RED sans commandes dangereuses inattendues.
