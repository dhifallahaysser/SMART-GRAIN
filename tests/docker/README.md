# Banc d'intégration Docker (laboratoire isolé)

Ce banc démarre Mosquitto, MySQL et Node-RED. Il ne simule pas les actionneurs physiques et ne certifie pas la sûreté du silo.

## Démarrage

Depuis `tests/docker` :

```bash
docker compose up --build -d
docker compose ps
docker compose logs -f node-red
```

Puis ouvrir `http://127.0.0.1:1880` et importer `node-red/flows_silo.json` via Menu > Import > sélectionner le fichier (le volume `flows.json` seul ne charge pas automatiquement le flow dans l'instance vierge).

Après import, modifier les configurations de connexion du flow :
- broker MQTT : hôte `mqtt`, port `1883` ;
- MySQL : hôte `db`, port `3306`, base `silo`, utilisateur `root`, mot de passe `silo_test_only`.

Déployer le flow. Installer Python et la dépendance puis envoyer des mesures :

```bash
pip install paho-mqtt
python ../../tests/simulate_capteurs.py --count 10 --interval 2
```

Vérifier dans Node-RED : statut MQTT, tableau de bord, nœud MySQL et table `mesures`.

## Arrêt / remise à zéro

```bash
docker compose down
# Efface aussi les données MySQL persistées (attention : suppression de données de test)
docker compose down -v
```

## Limites / sécurité

- Mosquitto anonyme et mot de passe MySQL de test : uniquement sur un ordinateur et un réseau de labo isolés. Ne pas exposer les ports ni utiliser en production.
- Le flow doit être importé puis ses paramètres de broker et MySQL modifiés dans l'éditeur Node-RED ; les identifiants intégrés au flow ne sont pas injectés automatiquement par Compose.
- Docker n'était pas disponible dans l'environnement de préparation : le démarrage réel des conteneurs n'a pas été exécuté ici.
- Ne branchez pas moteurs/trappe pendant les essais initiaux. Utilisez un arrêt d'urgence matériel et une procédure de validation des sécurités.
