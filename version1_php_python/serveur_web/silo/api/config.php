<?php
/* ================================================================
 *  Projet 19 – Smart Grain Silo : configuration commune de l'API
 * ================================================================ */

// Valeurs par défaut de XAMPP, remplaçables par des variables d'environnement
function reglage(string $nom, string $defaut): string {
    $v = getenv($nom);
    return $v === false ? $defaut : $v;
}
define('DB_HOST', reglage('SILO_DB_HOST', '127.0.0.1'));
define('DB_PORT', reglage('SILO_DB_PORT', '3306'));
define('DB_NAME', reglage('SILO_DB_NAME', 'silo'));
define('DB_USER', reglage('SILO_DB_USER', 'root'));
define('DB_PASS', reglage('SILO_DB_PASS', ''));

// Clé partagée avec la Raspberry Pi (SILO_API_KEY dans Node-RED). À changer hors d'un banc de test.
define('API_KEY', reglage('SILO_API_KEY', 'silo-secret-123'));

// Fuseau horaire des horodatages
date_default_timezone_set('Africa/Tunis');

/* ---------- En-têtes communs (JSON + CORS pour le tableau de bord) ---------- */
header('Content-Type: application/json; charset=utf-8');
header('Access-Control-Allow-Origin: *');
header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
header('Access-Control-Allow-Headers: Content-Type, X-API-Key');
if ($_SERVER['REQUEST_METHOD'] === 'OPTIONS') {   // requête de pré-vérification du navigateur
    http_response_code(204);
    exit;
}

/* ---------- Connexion PDO ---------- */
function db(): PDO {
    static $pdo = null;
    if ($pdo === null) {
        try {
            $pdo = new PDO(
                'mysql:host=' . DB_HOST . ';port=' . DB_PORT . ';dbname=' . DB_NAME . ';charset=utf8mb4',
                DB_USER, DB_PASS,
                [
                    PDO::ATTR_ERRMODE            => PDO::ERRMODE_EXCEPTION,
                    PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
                    PDO::ATTR_EMULATE_PREPARES   => false,
                ]
            );
            $pdo->exec("SET time_zone = '" . date('P') . "'");
        } catch (PDOException $e) {
            repondre(['ok' => false, 'erreur' => 'Connexion à la base impossible'], 500);
        }
    }
    return $pdo;
}

/* ---------- Utilitaires ---------- */
function repondre($data, int $code = 200): void {
    http_response_code($code);
    echo json_encode($data, JSON_UNESCAPED_UNICODE | JSON_PRESERVE_ZERO_FRACTION);
    exit;
}

function exiger_methode(string $m): void {
    if ($_SERVER['REQUEST_METHOD'] !== $m) {
        repondre(['ok' => false, 'erreur' => "Méthode $m attendue"], 405);
    }
}

function lire_json(): array {
    $data = json_decode(file_get_contents('php://input'), true);
    if (!is_array($data)) {
        repondre(['ok' => false, 'erreur' => 'JSON invalide'], 400);
    }
    return $data;
}

function verifier_cle(): void {
    $cle = $_SERVER['HTTP_X_API_KEY'] ?? '';
    if (!hash_equals(API_KEY, $cle)) {
        repondre(['ok' => false, 'erreur' => 'Clé API invalide'], 401);
    }
}

/* Convertit une valeur reçue en nombre borné, ou null si absente/invalide */
function nombre($v, float $min, float $max): ?float {
    if ($v === null || $v === '' || !is_numeric($v)) return null;
    $v = (float)$v;
    return ($v < $min || $v > $max) ? null : $v;
}
