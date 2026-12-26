<?php
/* POST /api/acquitter.php  (appelé par Node-RED, en-tête X-API-Key obligatoire)
 * Corps   : {"id":12,"acquittee_par":"Nom de l'opérateur"}
 * Réponse : {"ok":true,"modifiee":true}   modifiee = false si l'alarme était déjà acquittée ou n'existe pas
 */
require __DIR__ . '/config.php';
exiger_methode('POST');
verifier_cle();
$d = lire_json();

$id  = filter_var($d['id'] ?? null, FILTER_VALIDATE_INT, ['options' => ['min_range' => 1]]);
$par = is_string($d['acquittee_par'] ?? null) ? trim($d['acquittee_par']) : '';
if ($id === false || $id === null || $par === '' || mb_strlen($par) > 80) {
    repondre(['ok' => false, 'erreur' => 'ID ou opérateur invalide'], 400);
}

$st = db()->prepare('UPDATE alertes SET acquittee = 1, acquittee_le = NOW(), acquittee_par = ?
                     WHERE id = ? AND acquittee = 0');
$st->execute([$par, $id]);
repondre(['ok' => true, 'modifiee' => $st->rowCount() > 0]);
