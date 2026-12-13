<?php
// Shown inside an <iframe>. The meta refresh reloads only this panel every 2 s (NFR-06), no JavaScript.
require 'auth.php'; need();
$r = $pdo->query('SELECT *, TIMESTAMPDIFF(SECOND, updated_at, NOW()) AS age FROM robot_status WHERE id = 1')->fetch(PDO::FETCH_ASSOC);
$online = $r && $r['updated_at'] && $r['age'] <= 5 && $r['state'] !== 'OFFLINE';
$state = $online ? $r['state'] : 'OFFLINE';
$cls = ['IDLE' => 'ok', 'FAULT' => 'bad', 'OFFLINE' => ''][$state] ?? 'go';
$room = h($r['room'] ?? '');
$hints = ['IDLE' => 'Ready at the station.', 'DELIVERING' => "On its way to room $room.",
          'ARRIVED' => "At room $room. The guest enters the PIN; then staff carry the robot back to the station.",
          'FAULT' => 'Stopped. An administrator must resume it.',
          'OFFLINE' => 'Not connected. Check the robot, its Wi-Fi and the bridge.'];
$moving = in_array($state, ['DELIVERING', 'ARRIVED'], true);
$pos = $state === 'ARRIVED' ? 3 : (int)($r['last_junction'] ?? 0);
$nodes = ['Station', 'Junction 1', 'Junction 2', 'Room ' . ($r['room'] ?? '')];
?>
<!DOCTYPE html><html><head><meta charset="utf-8"><meta http-equiv="refresh" content="2">
<link rel="stylesheet" href="style.css"></head><body style="background:transparent"><div class="panel">
<div class="hero"><span class="dot <?= $cls ?>"></span>
  <div><div class="st"><?= h($state) ?></div><div class="hint"><?= $hints[$state] ?? '' ?></div></div></div>
<?php if ($moving): ?>
<div class="route">
<?php foreach ($nodes as $i => $n): ?>
  <?php if ($i) echo '<span class="l' . ($i <= $pos ? ' on' : '') . '"></span>'; ?>
  <div class="n<?= $i <= $pos ? ' on' : '' ?><?= $i === $pos ? ' here' : '' ?>"><i></i><?= h($n) ?></div>
<?php endforeach; ?>
</div>
<?php endif; ?>
<?php if ($online): ?>
<div class="tiles">
  <?php if ($r['battery'] === null): ?>
  <div class="tile"><small>Battery</small><b>n/a</b></div>
  <?php else: ?>
  <div class="tile"><small>Battery</small><b><?= (int)$r['battery'] ?>%</b><div class="bar"><i style="width:<?= (int)$r['battery'] ?>%"></i></div></div>
  <?php endif; ?>
  <div class="tile"><small>Compartment</small><b><?= $r['locked'] ? 'Locked' : 'Unlocked' ?></b></div>
  <div class="tile"><small>Item</small><b><?= $r['item'] ? 'Inside' : 'Empty' ?></b></div>
  <div class="tile<?= $r['obstacle'] ? ' warn' : '' ?>"><small>Path ahead</small><b><?= $r['obstacle'] ? 'Obstacle' : 'Clear' ?></b></div>
  <div class="tile"><small>Destination</small><b><?= $room !== '' ? 'Room ' . $room : 'None' ?></b></div>
</div>
<?php endif; ?>
</div></body></html>
