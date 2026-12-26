# V11 – Fondation utilisateurs et journal d'audit

## Livré
- `base_de_donnees/migration_securite_v11.sql` crée les tables `utilisateurs`,
  `sessions_utilisateurs` et `journal_audit`.
- Rôles prévus : `admin`, `operateur`, `lecture`.
- Mots de passe stockés sous forme de hash ; sessions stockées sous forme d'empreinte SHA-256.
- Aucun compte ou mot de passe par défaut n'est créé.

## Matrice de permissions à appliquer côté serveur
| Action | lecture | operateur | admin |
|---|---:|---:|---:|
| Consulter mesures et alarmes | Oui | Oui | Oui |
| Acquitter une alarme | Non | Oui | Oui |
| Changer de mode | Non | Oui | Oui |
| Commander les actionneurs | Non | Oui | Oui |
| Gérer les comptes et rôles | Non | Non | Oui |

## Conditions avant activation
1. Construire une API serveur d'authentification ; ne jamais accepter un rôle fourni par Angular.
2. Hacher les mots de passe avec Argon2id (préféré) ou bcrypt.
3. Générer des jetons cryptographiquement aléatoires et ne stocker que leur hash.
4. Utiliser un cookie `Secure`, `HttpOnly`, `SameSite=Strict` et protéger les requêtes contre CSRF.
5. Vérifier session, compte actif et rôle à chaque action sensible.
6. Écrire les événements d'audit côté serveur ; ne jamais laisser le navigateur publier directement sur MQTT.
7. Ajouter limitation de tentatives, expiration et révocation des sessions.

## Migration
Faire une sauvegarde, puis exécuter :
```bash
mysql -u <utilisateur_admin_db> -p silo < base_de_donnees/migration_securite_v11.sql
```
Créer le premier administrateur avec un script serveur sécurisé qui calcule un hash valide.

## Limite
Cette V11 prépare le schéma et le contrat de sécurité, mais **n'active pas encore une
page de connexion ni une authentification effective dans le dashboard Node-RED**.
Le nom demandé en V9 reste déclaratif tant qu'il n'est pas remplacé par une identité issue
d'une session serveur vérifiée. Ne pas exposer le système sur un réseau public avant cette intégration.
