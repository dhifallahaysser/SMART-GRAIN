<?php
/* POST /api/insert.php  (appelé par la Raspberry Pi, en-tête X-API-Key obligatoire)
 * Corps : {"temperature":31.2,"humidite":64,"niveau":58,
 *          "trappe":"ouverte","ventilateur":"on","led":"orange","buzzer":"off",
 *          "alertes":[{"type":"warn","message":"..."}],
 *          "classe_ia":"probleme",          classe donnée par l'IA (facultatif)
 *          "gaz":12,"fumee":false,          capteur MQ-2 (facultatif)
 *          "resoudre":["message"],          alertes à marquer résolues (facultatif)
 *          "age_s":0}                       ancienneté si l'envoi a été retardé par une coupure (facultatif)
 * Réponse : {"ok":true,"id_mesure":123,"commandes":[{"id":4,"actionneur":"trappe","etat":"fermee"}]}
 */
require __DIR__ . '/config.php';
exiger_methode('POST');
verifier_cle();
$d = lire_json();

$t = nombre($d['temperature'] ?? null, -40, 125);
$h = nombre($d['humidite'] ?? null, 0, 100);
$n = nombre($d['niveau'] ?? null, 0, 100);
$g = nombre($d['gaz'] ?? null, 0, 100);
$f = is_bool($d['fumee'] ?? null) ? (int)$d['fumee'] : null;

$classe = in_array($d['classe_ia'] ?? null, ['normal', 'probleme', 'critique', 'inconnu'], true) ? $d['classe_ia'] : null;
// Une ancienneté plutôt qu'une date : l'horloge de la Raspberry Pi peut être fausse
$age = (int)(nombre($d['age_s'] ?? null, 0, 7 * 86400) ?? 0);

$pdo = db();
$pdo->beginTransaction();
try {
    // 1. Mesure (seulement si au moins une valeur est présente)
    $idMesure = null;
    if ($t !== null || $h !== null || $n !== null || $f !== null) {
        $st = $pdo->prepare('INSERT INTO mesures (temperature, humidite, niveau, classe_ia, gaz, fumee, horodatage)
                             VALUES (?, ?, ?, ?, ?, ?, NOW() - INTERVAL ? SECOND)');
        $st->execute([$t, $h, $n === null ? null : (int)round($n), $classe,
                      $g === null ? null : (int)round($g), $f, $age]);
        $idMesure = (int)$pdo->lastInsertId();
    }

    // 2. État des actionneurs (valeurs contrôlées)
    $valides = [
        'trappe'      => ['ouverte', 'fermee'],
        'ventilateur' => ['on', 'off'],
        'led'         => ['vert', 'orange', 'rouge', 'off'],
        'buzzer'      => ['on', 'off'],
    ];
    $set = []; $params = [];
    foreach ($valides as $col => $choix) {
        if (isset($d[$col]) && in_array($d[$col], $choix, true)) {
            $set[] = "$col = ?";
            $params[] = $d[$col];
        }
    }
    if ($set) {
        $pdo->prepare('UPDATE etat_actionneurs SET ' . implode(', ', $set) . ' WHERE id = 1')
            ->execute($params);
    }

    // 3. Alertes
    if (!empty($d['alertes']) && is_array($d['alertes'])) {
        $st = $pdo->prepare('INSERT INTO alertes (type, message, horodatage) VALUES (?, ?, NOW() - INTERVAL ? SECOND)');
        foreach ($d['alertes'] as $a) {
            $type = in_array($a['type'] ?? '', ['info', 'warn', 'danger'], true) ? $a['type'] : 'info';
            $msg  = mb_substr(trim((string)($a['message'] ?? '')), 0, 255);
            if ($msg !== '') $st->execute([$type, $msg, $age]);
        }
    }
    if (!empty($d['resoudre']) && is_array($d['resoudre'])) {
        $st = $pdo->prepare('UPDATE alertes SET resolue = 1, resolue_le = NOW() - INTERVAL ? SECOND
                             WHERE resolue = 0 AND message = ?');
        foreach ($d['resoudre'] as $m) if (is_string($m)) $st->execute([$age, $m]);
    }

    // Une commande restée en attente (Raspberry hors ligne) ne doit pas s'exécuter bien plus tard
    $pdo->exec("DELETE FROM commandes WHERE statut = 'en_attente' AND cree_le < NOW() - INTERVAL 1 MINUTE");

    // 4. Commandes manuelles en attente -> renvoyées à la Raspberry puis marquées "envoyee"
    $cmds = $pdo->query("SELECT id, actionneur, etat FROM commandes
                         WHERE statut = 'en_attente' ORDER BY id FOR UPDATE")->fetchAll();
    if ($cmds) {
        $ids = array_column($cmds, 'id');
        $in  = implode(',', array_fill(0, count($ids), '?'));
        $pdo->prepare("UPDATE commandes SET statut = 'envoyee', envoyee_le = NOW() WHERE id IN ($in)")
            ->execute($ids);
    }

    $pdo->commit();
} catch (Throwable $e) {
    $pdo->rollBack();
    repondre(['ok' => false, 'erreur' => 'Erreur base de données'], 500);
}

foreach ($cmds as &$c) $c['id'] = (int)$c['id'];
repondre(['ok' => true, 'id_mesure' => $idMesure, 'commandes' => $cmds]);
