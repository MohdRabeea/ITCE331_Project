<?php
// Page frame shared by all pages: header, navigation and flash messages.
function flash($m) {
    $bad = !preg_match('/^(Command sent|Sender added|Receiver added|Saved|Deleted)/', $m);
    echo '<div class="msg' . ($bad ? ' bad' : '') . '">' . h($m) . '</div>';
}
function page_head($title) {
    global $pdo;
    $role = $_SESSION['role'] ?? '';
    $cur = basename($_SERVER['SCRIPT_NAME']);
    $unread = (int)$pdo->query('SELECT COUNT(*) FROM alerts WHERE is_read = 0')->fetchColumn();
    $links = $role === 'admin'
        ? ['status.php' => 'Status', 'queue.php' => 'Queue', 'users.php' => 'Users', 'alerts.php' => 'Alerts', 'log.php' => 'Event log']
        : ['dispatch.php' => 'Dispatch', 'queue.php' => 'Queue', 'alerts.php' => 'Alerts'];
    $subs = ['dispatch.php' => 'Send an item to a guest room.', 'status.php' => 'Watch and control the robot.',
             'queue.php' => 'Requests taken by phone.', 'users.php' => 'Sender accounts and guest PINs.',
             'alerts.php' => 'Problems and security warnings.', 'log.php' => 'Everything that happened, newest first.'];
    echo '<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>' . h($title) . ' - Delivery Robot</title><link rel="stylesheet" href="style.css"></head><body>
<header class="top"><div class="in"><a class="brand" href="index.php">Delivery Robot</a>';
    foreach ($links as $f => $label) {
        echo '<a class="nav' . ($f === $cur ? ' on' : '') . '" href="' . $f . '">' . $label
           . ($f === 'alerts.php' && $unread ? '<span class="badge">' . $unread . '</span>' : '') . '</a>';
    }
    echo '<a class="nav sp" href="logout.php">Log out (' . h($_SESSION['username']) . ')</a></div></header>
<main class="wrap"><div class="title"><h1>' . h($title) . '</h1><p>' . h($subs[$cur] ?? '') . '</p></div>';
}
function page_foot() { echo '</main></body></html>'; }
