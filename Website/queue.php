<?php
// Delivery queue page (UC-03): requests taken by phone.
require 'auth.php'; require 'layout.php'; need();
$msg = '';
$statuses = ['Pending', 'In transit', 'Delivered', 'Cancelled', 'Failed'];
$rooms = $pdo->query('SELECT room FROM receivers ORDER BY room')->fetchAll(PDO::FETCH_COLUMN);
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $a = $_POST['action'] ?? '';
    if ($a === 'add') {
        $room = $_POST['room'] ?? ''; $desc = trim($_POST['desc'] ?? '');
        if (!in_array($room, $rooms, true) || $desc === '') {
            $msg = 'Room number not configured, or description empty.';
        } else {
            $pdo->prepare('INSERT INTO queue (room, item_description, created_by) VALUES (?, ?, ?)')->execute([$room, $desc, $_SESSION['user_id']]);
            log_event("Queue request added: room $room");
        }
    } elseif ($a === 'update' && in_array($_POST['status'] ?? '', $statuses, true)) {
        $pdo->prepare('UPDATE queue SET status = ? WHERE id = ?')->execute([$_POST['status'], (int)$_POST['id']]);
    } elseif ($a === 'delete') {
        $pdo->prepare('DELETE FROM queue WHERE id = ?')->execute([(int)$_POST['id']]);
    }
}
$rows = $pdo->query('SELECT * FROM queue ORDER BY id DESC LIMIT 50')->fetchAll(PDO::FETCH_ASSOC);
page_head('Delivery queue');
if ($msg) flash($msg);
?>
<div class="card"><form method="post"><input type="hidden" name="action" value="add">
  <select name="room"><?php foreach ($rooms as $rm) echo '<option>' . h($rm) . '</option>'; ?></select>
  <input name="desc" placeholder="Item description" size="30" required>
  <button>Add request</button></form></div>
<div class="card"><table><tr><th>Time</th><th>Room</th><th>Item</th><th>Status</th><th></th></tr>
<?php foreach ($rows as $q): ?>
  <tr><form method="post"><input type="hidden" name="id" value="<?= $q['id'] ?>">
    <td><?= h($q['created_at']) ?></td><td><?= h($q['room']) ?></td><td><?= h($q['item_description']) ?></td>
    <td><select name="status"><?php foreach ($statuses as $s) echo '<option' . ($s === $q['status'] ? ' selected' : '') . '>' . $s . '</option>'; ?></select></td>
    <td><button name="action" value="update">Save</button> <button class="red" name="action" value="delete">Delete</button></td>
  </form></tr>
<?php endforeach; ?></table></div>
<?php page_foot();
