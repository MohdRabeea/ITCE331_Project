<?php
// Shared by every page: session, database, robot address, role checks (need()) and log_event().
if (session_status() === PHP_SESSION_NONE) session_start();
require_once __DIR__ . '/db.php';
require_once __DIR__ . '/config.php';

// need() = must be logged in; need('admin') = must also have that role (NFR-07)
function need($role = null) {
    if (!isset($_SESSION['user_id'])) { header('Location: login.php'); exit; }
    if ($role && $_SESSION['role'] !== $role) { http_response_code(403); exit('Not allowed for your role.'); }
}
function log_event($m) {
    global $pdo;
    $pdo->prepare('INSERT INTO event_log (message) VALUES (?)')->execute([$m]);
}
function h($s) { return htmlspecialchars((string)$s); }
function result_msg($r) {
    return !empty($r['ok']) ? 'Command sent.' : 'Not done: ' . ($r['error'] ?? 'unknown error');
}
