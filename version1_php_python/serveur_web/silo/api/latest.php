<?php
/* GET /api/latest.php  (tableau de bord)
 * Réponse : {"temperature":23.4,"humidite":56.1,"niveau":62,"gaz":12,"fumee":false,"horodatage":"2026-12-08 10:05:00",
 *            "trappe":"fermee","ventilateur":"off","led":"vert","buzzer":"off",
 *            "commandes_en_attente":0}
 */
require __DIR__ . '/config.php';
exiger_methode('GET');
$pdo = db();

$m = $pdo->query('SELECT temperature, humidite, niveau, gaz, fumee, horodatage
                  FROM mesures ORDER BY id DESC LIMIT 1')->fetch();
if (!$m) {
    repondre(['ok' => false, 'erreur' => 'Aucune mesure enregistrée'], 404);
}
$e = $pdo->query('SELECT trappe, ventilateur, led, buzzer FROM etat_actionneurs WHERE id = 1')->fetch() ?: [];
$attente = (int)$pdo->query("SELECT COUNT(*) FROM commandes WHERE statut = 'en_attente'")->fetchColumn();

repondre([
    'temperature' => $m['temperature'] === null ? null : (float)$m['temperature'],
    'humidite'    => $m['humidite']    === null ? null : (float)$m['humidite'],
    'niveau'      => $m['niveau']      === null ? null : (int)$m['niveau'],
    'gaz'         => $m['gaz']         === null ? null : (int)$m['gaz'],
    'fumee'       => $m['fumee']       === null ? null : (bool)$m['fumee'],
    'horodatage'  => $m['horodatage'],
] + $e + ['commandes_en_attente' => $attente]);
