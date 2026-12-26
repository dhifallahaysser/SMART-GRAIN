<?php
/* GET /api/alertes.php?limit=20  (tableau de bord)
 * Réponse : [{"id":8,"type":"warn","message":"Silo plein","horodatage":"2026-12-08 10:05:00",
 *              "acquittee":0,"acquittee_le":null,"acquittee_par":null,"resolue":0,"resolue_le":null}, ...]  (plus récentes d'abord)
 */
require __DIR__ . '/config.php';
exiger_methode('GET');

$limit = max(1, min((int)($_GET['limit'] ?? 20), 200));
$st = db()->prepare('SELECT id, type, message, horodatage, acquittee, acquittee_le, acquittee_par, resolue, resolue_le
                     FROM alertes ORDER BY id DESC LIMIT ?');
$st->bindValue(1, $limit, PDO::PARAM_INT);
$st->execute();

$rows = $st->fetchAll();
foreach ($rows as &$r) foreach (['id', 'acquittee', 'resolue'] as $c) $r[$c] = (int)$r[$c];
repondre($rows);
