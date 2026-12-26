-- ================================================================
--  Projet 19 – capteur de fumée / gaz MQ-2
--  À importer dans phpMyAdmin si la base « silo » existe déjà.
-- ================================================================
USE silo;
ALTER TABLE mesures
  ADD COLUMN IF NOT EXISTS gaz TINYINT UNSIGNED NULL AFTER classe_ia,
  ADD COLUMN IF NOT EXISTS fumee TINYINT(1) NULL AFTER gaz;
