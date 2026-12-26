# Déploiement sécurisé – V10

Ces exemples sont des modèles à adapter. Ils ne sont pas activés automatiquement dans le banc Docker local.

## 1. Protéger le dashboard et l'éditeur par Nginx

1. Installer Nginx devant Node-RED et adapter `nginx-silo.conf` (nom DNS et certificats TLS valides).
2. Créer le fichier d'identifiants :
   ```bash
   sudo apt install apache2-utils
   sudo htpasswd -c /etc/nginx/auth/silo.htpasswd operateur
   ```
   Ajouter un compte sans `-c` : `sudo htpasswd /etc/nginx/auth/silo.htpasswd autre_user`.
3. Restreindre le port 1880 : seul le proxy doit joindre Node-RED.
4. Le Basic Auth Nginx protège toutes les routes proxifiées, y compris `/ui` et ses WebSockets. Il fournit une authentification commune, pas des rôles métier.

## 2. Protéger l'éditeur Node-RED

1. Exécuter `node-red admin hash-pw` pour générer un hash bcrypt.
2. Définir `NODERED_ADMIN_USER` et `NODERED_ADMIN_HASH` dans l'environnement du service.
3. Fusionner `settings.js.snippet` dans le `settings.js` réellement utilisé.
4. Redémarrer Node-RED et vérifier qu'un accès non authentifié à l'éditeur est refusé.

`adminAuth` protège l'éditeur/API Node-RED. L'authentification Nginx est une couche distincte. La saisie du nom V9 reste déclarative : elle ne prouve pas l'identité de l'opérateur.

## 3. Rôles et traçabilité

Une vraie identité métier exige des comptes nominatifs, des mots de passe hachés, des sessions et une vérification côté serveur de chaque action (lecture, acquittement, commande). Ne jamais faire confiance à un rôle ou nom envoyé par le navigateur.

## 4. MQTT et MySQL

- Ne pas exposer Mosquitto avec `allow_anonymous true` sur un réseau partagé.
- Créer des comptes MQTT et ACL distincts pour capteurs et actionneurs ; utiliser TLS sur réseau non maîtrisé.
- Remplacer MySQL `root` par un compte applicatif à privilèges minimaux.
- Garder les secrets hors du dépôt Git et restreindre les ports 1880/1883/3306 au réseau interne.

## 5. Contrôles avant mise en service

- Tester le refus d'accès non authentifié à `/ui` et à l'éditeur.
- Vérifier que les ports Node-RED, MQTT et MySQL ne sont pas exposés à Internet.
- Tester révocation de compte et rotation des secrets.
- Tester les actionneurs déconnectés puis avec une charge factice.
- Conserver un arrêt d'urgence matériel indépendant du logiciel.

## Limites de la livraison

Les fichiers fournissent une base de configuration et une procédure ; ils ne créent pas automatiquement comptes, certificats, ACL MQTT ou rôles métier. Aucun test réseau, TLS ou matériel n'a été exécuté ici.
