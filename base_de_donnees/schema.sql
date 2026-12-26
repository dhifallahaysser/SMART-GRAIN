-- ================================================================
--  Projet 19 – Smart Grain Silo : base de données MySQL / MariaDB
--  Import : mysql -u root -p < schema.sql   (ou onglet "Importer" de phpMyAdmin)
-- ================================================================

CREATE DATABASE IF NOT EXISTS silo CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
USE silo;

-- Mesures envoyées par la Raspberry Pi
CREATE TABLE IF NOT EXISTS mesures (
  id           INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  temperature  DECIMAL(5,2)  NULL,          -- °C (DS18B20)
  humidite     DECIMAL(5,2)  NULL,          -- % (DHT22)
  niveau       TINYINT UNSIGNED NULL,       -- % (HC-SR04)
  classe_ia    VARCHAR(10) NULL,            -- normal / probleme / critique (IA)
  gaz          TINYINT UNSIGNED NULL,       -- % du signal MQ-2 (non étalonné)
  fumee        TINYINT(1) NULL,             -- 1 = fumée ou gaz, 0 = normal, NULL = préchauffage ou absent
  horodatage   DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  INDEX idx_horodatage (horodatage)
) ENGINE=InnoDB;

-- État actuel des actionneurs (une seule ligne, id = 1)
CREATE TABLE IF NOT EXISTS etat_actionneurs (
  id           TINYINT UNSIGNED PRIMARY KEY,
  trappe       ENUM('ouverte','fermee')               NOT NULL DEFAULT 'fermee',
  ventilateur  ENUM('on','off')                       NOT NULL DEFAULT 'off',
  led          ENUM('vert','orange','rouge','off')    NOT NULL DEFAULT 'vert',
  buzzer       ENUM('on','off')                       NOT NULL DEFAULT 'off',
  mis_a_jour   DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP
) ENGINE=InnoDB;
INSERT IGNORE INTO etat_actionneurs (id) VALUES (1);

-- Commandes manuelles de l'interface web, récupérées par la Raspberry Pi
CREATE TABLE IF NOT EXISTS commandes (
  id           INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  actionneur   ENUM('trappe','ventilateur') NOT NULL,
  etat         ENUM('ouverte','fermee','on','off') NOT NULL,
  statut       ENUM('en_attente','envoyee') NOT NULL DEFAULT 'en_attente',
  cree_le      DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  envoyee_le   DATETIME NULL,
  INDEX idx_statut (statut)
) ENGINE=InnoDB;

-- Historique des alertes
CREATE TABLE IF NOT EXISTS alertes (
  id           INT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  type         ENUM('info','warn','danger') NOT NULL,
  message      VARCHAR(255) NOT NULL,
  horodatage   DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,
  acquittee    TINYINT(1) NOT NULL DEFAULT 0,
  acquittee_le DATETIME NULL,
  acquittee_par VARCHAR(80) NULL,
  resolue      TINYINT(1) NOT NULL DEFAULT 0,
  resolue_le   DATETIME NULL,
  INDEX idx_horodatage (horodatage),
  INDEX idx_etat_alerte (acquittee, resolue)
) ENGINE=InnoDB;

-- Utilisateur dédié (optionnel, à exécuter seulement sur un serveur de production)
-- Avec XAMPP, l'API utilise le compte root (voir api/config.php).
-- CREATE USER IF NOT EXISTS 'silo_user'@'localhost' IDENTIFIED BY 'silo_pass';
-- GRANT SELECT, INSERT, UPDATE ON silo.* TO 'silo_user'@'localhost';
-- FLUSH PRIVILEGES;
