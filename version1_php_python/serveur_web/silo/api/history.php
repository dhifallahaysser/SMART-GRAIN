<?php
/* GET /api/history.php?limit=30  (tableau de bord)
 * Réponse : [{"temperature":..,"humidite":..,"niveau":..,"classe_ia":..,"gaz":..,"fumee":..,"horodatage":".."}, ...]  (du plus ancien au plus récent)
 */
require __DIR__ . '/config.php';
exiger_methode('GET');

$limit = (int)($_GET['limit'] ?? 30);
$limit = max(1, min($limit, 10000));

$st = db()->prepare('SELECT temperature, humidite, niveau, classe_ia, gaz, fumee, horodatage
                     FROM mesures ORDER BY id DESC LIMIT ?');
$st->bindValue(1, $limit, PDO::PARAM_INT);
$st->execute();

$rows = array_reverse($st->fetchAll());
foreach ($rows as &$r) {
    $r['temperature'] = $r['temperature'] === null ? null : (float)$r['temperature'];
    $r['humidite']    = $r['humidite']    === null ? null : (float)$r['humidite'];
    $r['niveau']      = $r['niveau']      === null ? null : (int)$r['niveau'];
    $r['gaz']         = $r['gaz']         === null ? null : (int)$r['gaz'];
    $r['fumee']       = $r['fumee']       === null ? null : (bool)$r['fumee'];
}
repondre($rows);
