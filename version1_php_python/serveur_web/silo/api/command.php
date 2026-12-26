<?php
/* POST /api/command.php  (boutons du tableau de bord)
 * Corps   : {"actionneur":"trappe","etat":"ouverte"}  ou  {"actionneur":"ventilateur","etat":"on"}
 * Réponse : {"ok":true,"id":5,"message":"Commande enregistrée, transmise au prochain cycle de la Raspberry Pi"}
 */
require __DIR__ . '/config.php';
exiger_methode('POST');
$d = lire_json();

$autorises = [
    'trappe'      => ['ouverte', 'fermee'],
    'ventilateur' => ['on', 'off'],
];
$act  = $d['actionneur'] ?? '';
$etat = $d['etat'] ?? '';
if (!isset($autorises[$act]) || !in_array($etat, $autorises[$act], true)) {
    repondre(['ok' => false, 'erreur' => 'Commande invalide'], 400);
}

$pdo = db();
// une nouvelle commande remplace une commande non encore transmise pour le même actionneur
$pdo->prepare("DELETE FROM commandes WHERE actionneur = ? AND statut = 'en_attente'")->execute([$act]);
$pdo->prepare('INSERT INTO commandes (actionneur, etat) VALUES (?, ?)')->execute([$act, $etat]);

repondre([
    'ok'      => true,
    'id'      => (int)$pdo->lastInsertId(),
    'message' => 'Commande enregistrée, transmise au prochain cycle de la Raspberry Pi',
]);
