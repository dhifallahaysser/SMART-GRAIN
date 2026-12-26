# Rapport d'audit technique – SMART-GRAIN-SILO V11

Date de vérification : 22 décembre 2026
Base vérifiée : archive `SMART_GRAIN_SILO_PATCHED_V11.zip`.

## Résultats vérifiés dans l'environnement d'analyse

- `tests_integration.py` : réussi ; 12 assertions comportementales rapportées.
- `tests_node_red.js` : réussi ; 12 assertions comportementales rapportées.
- `tests_dashboard_v8.py` : 6/6 contrôles réussis.
- `tests_dashboard_v9.py` : 10/10 contrôles réussis.
- `tests_security_v10.py` : 10/10 contrôles statiques réussis.
- `tests_security_v11.py` : 10/10 contrôles statiques réussis.
- JSON : `node-red/flows_silo.json` (71 nœuds), `tests/docker/flows_docker.json` (66 éléments) et `ia/modele_ia.json` lisibles.
- Python : 8 fichiers compilés syntaxiquement.
- PHP : 6 fichiers contrôlés par `php -l`, sans erreur de syntaxe.

## Points non vérifiés

- Arduino CLI absent : aucun sketch ESP32 compilé. La disponibilité et la compatibilité des bibliothèques doivent être vérifiées dans Arduino IDE ou PlatformIO.
- Docker absent : aucun conteneur, broker Mosquitto, serveur MySQL ou Node-RED démarré.
- Aucun test MQTT en réseau, aucune insertion MySQL en direct, aucun test navigateur du dashboard.
- Aucun test physique des capteurs, servomoteur, moteur pas-à-pas, buzzer ou arrêt d'urgence.
- La V11 fournit le schéma SQL et les exigences d'authentification, mais ne met pas en place une API de connexion complète ni une vérification effective des rôles sur chaque action.
- Le broker du banc Docker est configuré avec `allow_anonymous true` : acceptable uniquement pour un banc local isolé, à remplacer avant tout usage partagé.
- Le modèle IA est associé à un dataset synthétique/règle-généré ; ses scores ne démontrent pas la performance sur des données réelles de silo.

## Verdict

**Prototype logiciel avancé, non certifié et non prêt pour une exploitation réelle.**

La validation suivante doit être faite sur le PC de développement : démarrage Docker, vérification de Node-RED/MQTT/MySQL, publication de mesures simulées, contrôle des enregistrements SQL, puis essais matériels progressifs avec actionneurs sécurisés et arrêt d'urgence indépendant.

Ne pas connecter les moteurs à une installation réelle avant revue électrique/mécanique et essais de sécurité.
