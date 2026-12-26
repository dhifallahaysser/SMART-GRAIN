-- ================================================================
--  Projet 19 – mise à jour de la base pour la version Node-RED
--  À importer UNE fois dans phpMyAdmin (onglet Importer) si la base
--  « silo » existe déjà. Ajoute la colonne de classification IA.
-- ================================================================
USE silo;
ALTER TABLE mesures ADD COLUMN IF NOT EXISTS classe_ia VARCHAR(10) NULL AFTER niveau;
