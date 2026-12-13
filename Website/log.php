<?php
// Event log page (UC-14, administrator).
require 'auth.php'; require 'layout.php'; need('admin');
$q = trim($_GET['q'] ?? ''); $d = trim($_GET['d'] ?? '');
$sql = 'SELECT * FROM event_log WHERE 1'; $args = [];
if ($q !== '') { $sql .= ' AND message LIKE ?'; $args[] = "%$q%"; }
if ($d !== '') { $sql .= ' AND DATE(created_at) = ?'; $args[] = $d; }
$st = $pdo->prepare($sql . ' ORDER BY id DESC LIMIT 200');
$st->execute($args);
$rows = $st->fetchAll(PDO::FETCH_ASSOC);
page_head('Event log');
?>
<div class="card"><form method="get">
  <input name="q" placeholder="Event type or text" value="<?= h($q) ?>">
  <input type="date" name="d" value="<?= h($d) ?>">
  <button>Filter</button> <a href="log.php">Clear</a></form></div>
<div class="card">
<?php if (!$rows): ?><p class="note">No events found.</p><?php else: ?>
<table><tr><th>Time</th><th>Event</th></tr>
<?php foreach ($rows as $e) echo '<tr><td>' . h($e['created_at']) . '</td><td>' . h($e['message']) . '</td></tr>'; ?>
</table><?php endif; ?></div>
<?php page_foot();
