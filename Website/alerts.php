<?php
// Alerts page (UC-13): failure and security alerts, mark as read.
require 'auth.php'; require 'layout.php'; need();
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    if (($_POST['action'] ?? '') === 'all') $pdo->exec('UPDATE alerts SET is_read = 1');
    else $pdo->prepare('UPDATE alerts SET is_read = 1 WHERE id = ?')->execute([(int)($_POST['id'] ?? 0)]);
}
$rows = $pdo->query('SELECT * FROM alerts ORDER BY id DESC LIMIT 100')->fetchAll(PDO::FETCH_ASSOC);
page_head('Alerts');
?>
<div class="card">
<?php if (!$rows): ?><p class="note">No alerts. Everything is running normally.</p><?php else: ?>
<form method="post"><button class="grey" name="action" value="all">Mark all as read</button></form>
<table><tr><th>Time</th><th>Type</th><th>Detail</th><th></th></tr>
<?php foreach ($rows as $a): ?>
  <tr style="<?= $a['is_read'] ? 'color:#888' : 'font-weight:bold' ?>">
    <td><?= h($a['created_at']) ?></td><td><?= h($a['code']) ?></td><td><?= h($a['detail']) ?></td>
    <td><?php if (!$a['is_read']): ?><form method="post"><input type="hidden" name="id" value="<?= $a['id'] ?>"><button>Mark read</button></form><?php endif; ?></td>
  </tr>
<?php endforeach; ?></table><?php endif; ?>
</div>
<?php page_foot();
