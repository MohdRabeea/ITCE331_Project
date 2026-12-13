<?php
// Dispatch page (UC-04, sender): choose a room, unlock for loading, send the robot.
require 'auth.php'; require 'layout.php'; need('sender');
$msg = '';
$rooms = $pdo->query('SELECT room, pin FROM receivers ORDER BY room')->fetchAll(PDO::FETCH_KEY_PAIR);
$state = $pdo->query('SELECT state FROM robot_status WHERE id = 1')->fetchColumn();
$room = $_POST['room'] ?? '';

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $a = $_POST['action'] ?? '';
    if ($a === 'unlock') {                       // FR-07 loading, FR-30 retrieval
        $r = robot_cmd(['type' => 'unlock']);
        log_event('Unlock requested by ' . $_SESSION['username']);
        $msg = result_msg($r);
    } elseif ($a === 'dispatch') {               // FR-06
        if (!isset($rooms[$room])) {
            $msg = 'Select a destination room first.';
        } else {
            $r = robot_cmd(['type' => 'dispatch', 'room' => $room, 'pin' => $rooms[$room]]);
            $msg = result_msg($r);
            if (!empty($r['ok'])) {
                $q = $pdo->prepare("SELECT id FROM queue WHERE room = ? AND status = 'Pending' ORDER BY id LIMIT 1");
                $q->execute([$room]);
                if ($id = $q->fetchColumn()) {
                    $pdo->prepare("UPDATE queue SET status = 'In transit' WHERE id = ?")->execute([$id]);
                } else {
                    $pdo->prepare("INSERT INTO queue (room, item_description, status, created_by) VALUES (?, 'Direct dispatch', 'In transit', ?)")
                        ->execute([$room, $_SESSION['user_id']]);
                }
                log_event("Dispatch to room $room by " . $_SESSION['username']);
            }
        }
    } elseif ($a === 'cancel') {                 // FR-12: only before departure
        if ($state !== 'IDLE') {
            $msg = 'The robot has already left. Ask the administrator to cancel.';
        } else {
            $r = robot_cmd(['type' => 'cancel']);
            log_event('Dispatch cancelled by ' . $_SESSION['username']);
            $msg = result_msg($r);
        }
    }
}
page_head('Dispatch');
if ($msg) flash($msg);
?>
<div class="card"><iframe class="frame" src="status_panel.php"></iframe></div>
<form method="post" class="steps">
  <section class="step"><h3><span>1</span>Choose the room</h3>
    <div class="rooms">
    <?php foreach ($rooms as $rm => $pin): ?>
      <input type="radio" name="room" id="r<?= h($rm) ?>" value="<?= h($rm) ?>" <?= $room === $rm ? 'checked' : '' ?>>
      <label for="r<?= h($rm) ?>">Room <?= h($rm) ?></label>
    <?php endforeach; ?>
    </div></section>
  <section class="step"><h3><span>2</span>Load the item</h3>
    <p>Click Unlock, open the door, place the item inside and close the door. You have 60 seconds.</p>
    <button name="action" value="unlock">Unlock compartment</button></section>
  <section class="step"><h3><span>3</span>Send the robot</h3>
    <p>The compartment locks before the robot leaves.</p>
    <div class="actions"><button name="action" value="dispatch">Dispatch</button>
    <button class="ghost" name="action" value="cancel">Cancel dispatch</button></div>
    <p class="note">Collecting a returned item? Just click Unlock in step 2.</p></section>
</form>
<?php page_foot();
