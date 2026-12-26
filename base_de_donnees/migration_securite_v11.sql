-- V11 : fondation SQL pour comptes nominatifs et journal d'audit.
-- Sauvegarder la base avant exécution. Hash Argon2id/bcrypt calculé côté serveur.
USE silo;
CREATE TABLE IF NOT EXISTS utilisateurs (
 id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
 username VARCHAR(80) NOT NULL,
 password_hash VARCHAR(255) NOT NULL,
 role ENUM('admin','operateur','lecture') NOT NULL DEFAULT 'lecture',
 actif TINYINT(1) NOT NULL DEFAULT 1,
 cree_le DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
 modifie_le DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
 derniere_connexion DATETIME NULL,
 UNIQUE KEY uq_utilisateurs_username (username),
 INDEX idx_utilisateurs_role_actif (role, actif)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
CREATE TABLE IF NOT EXISTS sessions_utilisateurs (
 id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
 utilisateur_id BIGINT UNSIGNED NOT NULL,
 token_hash CHAR(64) NOT NULL,
 cree_le DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
 expire_le DATETIME NOT NULL,
 revoquee_le DATETIME NULL,
 UNIQUE KEY uq_sessions_token_hash (token_hash),
 INDEX idx_sessions_utilisateur_expire (utilisateur_id, expire_le),
 CONSTRAINT fk_sessions_utilisateur FOREIGN KEY (utilisateur_id)
  REFERENCES utilisateurs(id) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
CREATE TABLE IF NOT EXISTS journal_audit (
 id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
 utilisateur_id BIGINT UNSIGNED NULL,
 username_snapshot VARCHAR(80) NOT NULL,
 action ENUM('connexion','deconnexion','acquittement_alarme','commande_actionneur',
  'changement_mode','creation_utilisateur','modification_role','desactivation_utilisateur') NOT NULL,
 cible_type VARCHAR(40) NULL,
 cible_id VARCHAR(80) NULL,
 details JSON NULL,
 adresse_ip VARCHAR(45) NULL,
 horodatage DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
 INDEX idx_audit_date (horodatage),
 INDEX idx_audit_user_date (utilisateur_id, horodatage),
 CONSTRAINT fk_audit_utilisateur FOREIGN KEY (utilisateur_id)
  REFERENCES utilisateurs(id) ON DELETE SET NULL
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
-- Aucun compte par défaut : créer le premier administrateur via un outil serveur sécurisé.
