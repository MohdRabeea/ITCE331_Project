<?php
// User management (UC-02, administrator): sender accounts and receivers (room + 4-digit PIN).
require 'auth.php'; require 'layout.php'; need('admin');
$msg = '';
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $a = $_POST['action'] ?? ''; $id = (int)($_POST['id'] ?? 0);
    $user = trim($_POST['username'] ?? ''); $pw = $_POST['password'] ?? '';
    $room = trim($_POST['room'] ?? ''); $pin = trim($_POST['pin'] ?? ''); $guest = trim($_POST['guest'] ?? '');
    try {
        if (in_array($a, ['add_sender', 'save_sender']) && ($user === '' || $pw === '')) {
            $msg = 'Username and password are required.';
        } elseif (in_array($a, ['add_receiver', 'save_receiver']) && ($room === '' || !preg_match('/^\d{4}$/', $pin))) {
            $msg = 'Room is required and the PIN must be exactly 4 digits.';
        } elseif ($a === 'add_sender') {
            $pdo->prepare("INSERT INTO users (username, password, role) VALUES (?, ?, 'sender')")->execute([$user, $pw]);
            log_event("Sender account created: $user"); $msg = 'Sender added.';
        } elseif ($a === 'save_sender') {
            $pdo->prepare("UPDATE users SET username = ?, password = ? WHERE id = ? AND role = 'sender'")->execute([$user, $pw, $id]);
            log_event("Sender account edited: $user"); $msg = 'Saved.';
        } elseif ($a === 'del_sender') {
            $pdo->prepare("DELETE FROM users WHERE id = ? AND role = 'sender'")->execute([$id]);
            log_event("Sender account deleted (id $id)"); $msg = 'Deleted.';
        } elseif ($a === 'add_receiver') {
            $pdo->prepare('INSERT INTO receivers (room, guest_name, pin) VALUES (?, ?, ?)')->execute([$room, $guest, $pin]);
            log_event("Receiver added: room $room"); $msg = 'Receiver added.';
        } elseif ($a === 'save_receiver' || $a === 'del_receiver') {
            $old = $pdo->prepare('SELECT room FROM receivers WHERE id = ?'); $old->execute([$id]);
            $oldRoom = $old->fetchColumn();
            $busy = $pdo->prepare("SELECT COUNT(*) FROM queue WHERE room = ? AND status = 'In transit'");
            $busy->execute([$oldRoom]);
            if ($busy->fetchColumn() > 0 && $a === 'del_receiver') {
                $msg = 'This room has an active delivery. Try again when it ends.';
            } elseif ($a === 'save_receiver') {
                $pdo->prepare('UPDATE receivers SET room = ?, guest_name = ?, pin = ? WHERE id = ?')->execute([$room, $guest, $pin, $id]);
                log_event("Receiver edited: room $room"); $msg = 'Saved.';
            } else {
                $pdo->prepare('DELETE FROM receivers WHERE id = ?')->execute([$id]);
                log_event("Receiver deleted: room $oldRoom"); $msg = 'Deleted.';
            }
        }
    } catch (PDOException $e) {
        $msg = $e->getCode() == 23000 ? 'Duplicate username, room number or PIN.' : 'Storage error. No change made.';
    }
}
$senders = $pdo->query("SELECT * FROM users WHERE role = 'sender' ORDER BY username")->fetchAll(PDO::FETCH_ASSOC);
$recvs = $pdo->query('SELECT * FROM receivers ORDER BY room')->fetchAll(PDO::FETCH_ASSOC);
page_head('Users');
if ($msg) flash($msg);
?>
<div class="card"><h3>Senders</h3>
<form method="post"><input type="hidden" name="action" value="add_sender">
  <input name="username" placeholder="Username"> <input name="password" placeholder="Password"> <button>Add sender</button></form>
<table><?php foreach ($senders as $u): ?>
  <tr><form method="post"><input type="hidden" name="id" value="<?= $u['id'] ?>">
    <td><input name="username" value="<?= h($u['username']) ?>"></td>
    <td><input name="password" value="<?= h($u['password']) ?>"></td>
    <td><button name="action" value="save_sender">Save</button> <button class="red" name="action" value="del_sender">Delete</button></td>
  </form></tr>
<?php endforeach; ?></table></div>
<div class="card"><h3>Receivers (room and 4-digit PIN)</h3>
<form method="post"><input type="hidden" name="action" value="add_receiver">
  <input name="room" placeholder="Room" size="6"> <input name="guest" placeholder="Guest name"> <input name="pin" placeholder="PIN" size="5" maxlength="4"> <button>Add receiver</button></form>
<table><?php foreach ($recvs as $r): ?>
  <tr><form method="post"><input type="hidden" name="id" value="<?= $r['id'] ?>">
    <td><input name="room" value="<?= h($r['room']) ?>" size="6"></td>
    <td><input name="guest" value="<?= h($r['guest_name']) ?>"></td>
    <td><input name="pin" value="<?= h($r['pin']) ?>" size="5" maxlength="4"></td>
    <td><button name="action" value="save_receiver">Save</button> <button class="red" name="action" value="del_receiver">Delete</button></td>
  </form></tr>
<?php endforeach; ?></table></div>
<?php page_foot();
