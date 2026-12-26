# Projet 19 – Système IoT de surveillance d'un silo de céréales (version Node-RED)

ESP32 capteurs ──MQTT──► Mosquitto ──► **Node-RED** (passerelle + logique + IA + tableau de bord) ──HTTP──► **API REST PHP** (serveur distant) ──► MySQL
ESP32 actionneurs ◄──MQTT── Node-RED

## Contenu

| Dossier | Contenu |
|---|---|
| `esp32_capteurs/` | Nœud capteurs (DS18B20, DHT22, HC-SR04, LCD). Sans DS18B20, un BMP280/BME280 donne provisoirement la température de l'air (SDA GPIO32, SCL GPIO33, 3V3). MQ-2 facultatif pour la fumée et les gaz (AO sur GPIO34 par un pont diviseur 10 kΩ / 20 kΩ). Affiche aussi le mode envoyé par Node-RED (`silo/lcd`). |
| `esp32_actionneurs/` | Nœud actionneurs (servo, moteur pas à pas, LED RGB, buzzer). |
| `node-red/flows_silo.json` | Le flow complet à importer dans Node-RED. |
| `ia/` | `train_ia.py` (entraînement), `modele_ia.json` (modèle), `dataset_silo.csv`, `rapport_ia.txt`. |
| `base_de_donnees/` | `schema.sql` (installation neuve) ; `migration_node_red.sql` puis `migration_mq2.sql` (base déjà créée). |
| `documentation/cablage.html` | Schémas de câblage. |
| `version1_php_python/serveur_web/silo/` | Serveur distant : API REST PHP et interface web HTML, utilisées par Node-RED. |
| `version1_php_python/raspberry_pi/` | Ancien script Python, remplacé par Node-RED. Ne pas lancer en même temps. |

## Fonctions

- **3 modes de contrôle** (liste « Mode de contrôle » du tableau de bord) :
  - *Automatique* : trappe et ventilateur pilotés par les seuils (25 °C, 35 °C, 70 %).
  - *Manuel* : interrupteurs Trappe et Ventilateur.
  - *Programmé* : ventilation de M minutes toutes les N minutes (10 et 2 par défaut), message sur le LCD.
  - Sécurité dans tous les modes : LED et buzzer automatiques, ventilation forcée si T > 35 °C.
  - Fumée ou gaz (MQ-2) : LED rouge, buzzer, trappe fermée et ventilateur arrêté dans tous les modes, même si T > 35 °C, pour ne pas attiser un feu. L'alerte est relative à l'air propre relevé après 2 min de préchauffage ; le MQ-2 n'est pas étalonné et ne remplace pas un détecteur d'incendie.
- **IA** : arbre de décision (95 % de précision) qui classe chaque mesure en normal / problème / critique.
- **Stockage** : chaque mesure (avec sa classe IA) et chaque alerte sont envoyées par HTTP à l'API REST, qui les insère dans MySQL.
- **Serveur injoignable** : jusqu'à 2000 envois sont gardés en mémoire, puis rattrapés dans l'ordre avec leur heure d'origine. La file est perdue si Node-RED redémarre. La régulation et les alarmes locales continuent.
- **Commande depuis l'interface web** : exécutée en 5 s environ. En mode automatique ou programmé, elle passe le silo en manuel pendant 10 min, puis le mode précédent revient.
- **Export Excel** : bouton qui télécharge un CSV (séparateur `;`, virgule décimale).
- **Surveillance** : alerte si un ESP32 se déconnecte ou si aucune mesure n'arrive pendant 30 s.

## Installation (Windows)

1. **XAMPP** : démarrer Apache et MySQL. Dans phpMyAdmin > Importer :
   - base déjà créée → `base_de_donnees/migration_node_red.sql`, puis `base_de_donnees/migration_mq2.sql`
   - sinon → `base_de_donnees/schema.sql`
   Copier ensuite `version1_php_python/serveur_web/silo/` dans `C:\xampp\htdocs\silo\`.
   Interface web : **http://localhost/silo/**
2. **Mosquitto** démarré, avec `listener 1883` et `allow_anonymous true` dans `mosquitto.conf`.
3. **Node.js** (version LTS) depuis nodejs.org, puis dans une invite de commandes :
   ```
   npm install -g --unsafe-perm node-red
   node-red
   ```
4. Ouvrir http://127.0.0.1:1880 → menu ≡ → **Gérer la palette** → **Installer** :
   `node-red-dashboard`.
5. Menu ≡ → **Importer** → choisir `node-red/flows_silo.json` → **Importer** → **Déployer**.
6. Configurer le chemin du modèle IA sans chemin utilisateur codé en dur :
   - Ouvrir CMD dans le dossier du projet.
   - Définir la variable d'environnement avant de démarrer Node-RED :
     ```cmd
     set SILO_MODEL_PATH=%CD%\ia\modele_ia.json
     set SILO_API_URL=http://127.0.0.1/silo/api
     node-red
     ```
   - Importer le flow, puis vérifier que le nœud `modele_ia.json (chemin via SILO_MODEL_PATH)` charge le fichier. Si Node-RED tourne comme service, définir `SILO_MODEL_PATH` dans l'environnement du service.
   - Si l'API est sur une autre machine que Node-RED (Raspberry Pi), remplacer `127.0.0.1` par l'adresse IP du serveur.
7. Tableau de bord : **http://127.0.0.1:1880/ui**

## Réentraîner l'IA

```
pip install scikit-learn numpy
python ia\train_ia.py
```
Puis redéployer dans Node-RED (le modèle est rechargé au démarrage du flow).


## Configuration et sécurité (prototype)

- Le flow Node-RED utilise `$(SILO_MODEL_PATH)` pour éviter le chemin Windows d'un seul utilisateur. La variable doit être présente dans l'environnement du processus Node-RED.
- Node-RED n'accède plus à MySQL : il utilise `SILO_API_URL` et `SILO_API_KEY`. La même clé doit être définie côté serveur (`SILO_API_KEY` ou `api/config.php`). Changez la clé par défaut hors d'un banc de test.
- L'accès MySQL se règle dans `api/config.php` ou par `SILO_DB_HOST`, `SILO_DB_PORT`, `SILO_DB_NAME`, `SILO_DB_USER`, `SILO_DB_PASS`. Par défaut : compte `root` sans mot de passe de XAMPP, à remplacer sur un réseau partagé.
- `command.php` et les lectures de l'API ne demandent pas de clé : toute personne ayant accès au site peut commander la trappe et le ventilateur. Réserver le site à un réseau de confiance.
- Mosquitto avec `allow_anonymous true` est uniquement conseillé pour un banc de test isolé. Ne l'exposez pas à Internet ou à un réseau de production.
- Le dataset IA est synthétique / généré par règles : la performance affichée n'est pas une validation agronomique sur silo réel.
- Testez d'abord les commandes sans moteur ni trappe connectés, puis avec alimentation/actionneurs sécurisés et arrêt d'urgence.

## Dépannage rapide

- **Modèle IA non chargé** : vérifiez `echo %SILO_MODEL_PATH%` dans le même terminal que Node-RED, le chemin du fichier et le statut du nœud de chargement.
- **« Serveur distant injoignable »** : ouvrir `http://127.0.0.1/silo/api/alertes.php`, qui doit répondre du JSON. Vérifier Apache, MySQL et `SILO_API_URL`. « Clé API refusée » : les deux `SILO_API_KEY` sont différentes.
- **Pas de mesures** : vérifiez Wi-Fi, IP broker, Mosquitto actif et topic `silo/capteurs`.
- **Dashboard vide** : installez la palette Dashboard demandée par le README et vérifiez le déploiement du flow.

## Corrections techniques (revue statique)

- Node-RED filtre maintenant les valeurs de température (-10 à 80 °C), humidité (0 à 100 %) et niveau (0 à 100 %) avant décision et insertion.
- Le chargement du modèle IA vérifie la structure de l'arbre et le classificateur limite la traversée pour éviter une boucle si le JSON est endommagé.
- Les commandes manuelles vérifient l'action et la valeur attendue. Les réglages du programme sont bornés : intervalle 2–1440 min et durée 1–120 min.
- Si la connexion MQTT de l'ESP32 actionneurs tombe pendant une alerte critique, la ventilation et le buzzer sont maintenus localement jusqu'à la reconnexion ; hors alerte, ils sont arrêtés. Ce nœud n'ayant pas de capteur de température, une surchauffe qui débute pendant la coupure n'est pas détectée. La trappe reste en position actuelle : son mouvement automatique en panne réseau doit être décidé selon l'analyse de risque du silo réel.
- Le JSON IA indique maintenant que son score est obtenu sur des données synthétiques. Il ne constitue pas une validation terrain.

### Vérifications réalisées dans cette livraison

- JSON Node-RED valide (77 nœuds) et syntaxe JavaScript des 23 fonctions vérifiée.
- Syntaxe Python vérifiée et script d'entraînement exécuté avec succès.
- Chaîne MQTT → Node-RED → HTTP → API PHP → base testée avec PHP et MariaDB de XAMPP sur une base temporaire, coupure du serveur comprise (ESP32 simulés, serveur PHP intégré au lieu d'Apache).
- **Non vérifiés** : exécution sur ESP32 et Raspberry Pi réels, actionneurs physiques, calibration des capteurs et essais de sécurité en silo.

## Test de cohérence sans matériel

Depuis la racine du projet, exécuter :

```bash
python tests_integration.py
```

Ce script vérifie les IDs et liens du flow Node-RED, la structure du JSON IA, les classes et plages du dataset ainsi que la présence des tables SQL attendues. Il s'agit d'un test statique, pas d'un test de communication en direct.

### Test MQTT/MySQL réel (banc de test uniquement)

1. Démarrer Mosquitto, MySQL et Node-RED, puis importer le flow et vérifier le dashboard.
2. Utiliser un client MQTT pour publier une trame JSON valide sur `silo/capteurs`, avec les clés numériques `temperature`, `humidite`, `niveau`.
3. Vérifier que les widgets changent, qu'une ligne est ajoutée dans `mesures`, et qu'une alerte est ajoutée lorsque les seuils sont franchis.
4. Publier une trame avec une valeur hors plage ou un champ manquant : cette valeur est enregistrée à `NULL` et les autres restent traitées (la protection température fonctionne même si un autre capteur est en panne). Après 3 trames de suite, une alerte « Capteur en défaut » apparaît. Une trame sans aucune valeur valide est ignorée et ne rafraîchit pas le watchdog.
5. Arrêter l'émetteur capteur : après 30 secondes sans aucune valeur valide, le flow doit produire une alerte.
6. Tester les commandes manuel/programmé sans moteur ni trappe raccordés. Confirmer ensuite l'état MQTT publié par l'ESP32 actionneurs.

Ne jamais exécuter les essais d'actionneurs sans arrêt d'urgence, protections mécaniques et vérification du câblage.

## Tests logiciels (sans matériel)

Depuis la racine du projet, avec Python 3 et Node.js installés :

```bash
python tests_integration.py
node tests_node_red.js
```

`tests_integration.py` contrôle la structure du flow Node-RED, ses liens, l'arbre IA, le dataset et le schéma SQL. Si Node.js est présent, il lance aussi `tests_node_red.js`, qui exécute des tests comportementaux ciblés des fonctions Node-RED avec des mocks de contexte. Ces tests ne remplacent pas un essai avec un broker MQTT, une base MySQL, Node-RED en service ni les ESP32 physiques.

## Utilisation avec XAMPP et Docker (Windows)

1. Démarrer Apache et MySQL dans le panneau XAMPP, puis Docker Desktop.
2. Dans `tests/docker/` : `docker compose up -d mqtt node-red`.
3. Interface web principale : http://localhost/silo/ ; tableau de bord Node-RED (modes, IA, export) : http://localhost:1880/ui.

Node-RED joint l'API de XAMPP par `SILO_API_URL=http://host.docker.internal/silo/api`. L'ancienne version PostgreSQL est conservée dans `tests/docker/flows_postgresql_sauvegarde.json` et `docker-compose_sauvegarde_postgresql.yml`.

## Démonstration sans matériel

`python tests/simulateur_demo.py` simule les deux ESP32 (`pip install paho-mqtt` si besoin). Taper un chiffre puis Entrée :
1 normal, 2 échauffement, 3 température critique, 4 humidité, 5 silo plein, 6 presque vide, 7 capteur en panne, 8 fumée ou gaz, `q` quitter.
Avec `--auto`, les situations s'enchaînent en boucle. Les mesures sont fictives mais enregistrées dans la base. Le simulateur refuse de démarrer si un ESP32 réel est connecté.

## Banc d'intégration Docker (nouveau)

Un environnement local de test Mosquitto + MySQL + Node-RED est fourni dans `tests/docker/` avec un flow configuré pour les noms de services Docker et un simulateur MQTT de capteurs dans `tests/simulate_capteurs.py`. Consultez `tests/docker/README.md` avant de lancer. Ce banc est réservé au laboratoire isolé ; il ne remplace pas les tests sur matériel ni une validation de sécurité.


## V7 – Historique et acquittement des alarmes
Consulter `HISTORIQUE_ALARMES_V7.md`. Les alarmes sont conservées dans MySQL et le dashboard permet leur acquittement. Pour une base existante, appliquer `base_de_donnees/migration_alertes_v7.sql` une seule fois.


## V8 – Historique des alarmes

Le dashboard inclut désormais des filtres Toutes / En attente / Acquittées et un compteur des alarmes non acquittées. Un test de régression ciblé est disponible : `python tests_dashboard_v8.py`. Voir `DASHBOARD_V8.md`.


## V10 – Sécurisation du déploiement
Consulter `deployment/security/README_SECURITE.md` pour les modèles Nginx/TLS, `adminAuth` Node-RED, MQTT/MySQL et les limites de la traçabilité V9. Ces modèles doivent être configurés avant toute exposition réseau. Lancer `python tests_security_v10.py` pour les contrôles statiques.


## V11 – Comptes et journal d’audit
Voir `SECURITE_AUTH_V11.md` et `base_de_donnees/migration_securite_v11.sql`. Cette livraison prépare le schéma des utilisateurs, sessions et événements d’audit ; elle ne constitue pas encore une authentification active du dashboard.
