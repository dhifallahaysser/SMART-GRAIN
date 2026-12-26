-- Migration SMART-GRAIN-SILO : suivi acquittement / résolution des alarmes
-- À exécuter une seule fois dans la base silo existante.
USE silo;
ALTER TABLE alertes
  ADD COLUMN acquittee TINYINT(1) NOT NULL DEFAULT 0,
  ADD COLUMN acquittee_le DATETIME NULL,
  ADD COLUMN acquittee_par VARCHAR(80) NULL,
  ADD COLUMN resolue TINYINT(1) NOT NULL DEFAULT 0,
  ADD COLUMN resolue_le DATETIME NULL,
  ADD INDEX idx_etat_alerte (acquittee, resolue);
