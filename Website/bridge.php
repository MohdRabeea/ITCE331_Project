<?php
// Run from a terminal:  C:\xampp\php\php.exe bridge.php
// Polls GET /status every second. This is also the heartbeat (FR-38): if it stops, the robot returns to station.
require __DIR__ . '/db.php';
require __DIR__ . '/config.php';

function ev($pdo, $m) { $pdo->prepare('INSERT INTO event_log (message) VALUES (?)')->execute([$m]); }

$prev = 'OFFLINE'; $wasOnline = false;
echo "bridge running, polling " . ROBOT_URL . "/status every 1 s (Ctrl+C to stop)\n";

while (true) {
    $ch = curl_init(ROBOT_URL . '/status');
    curl_setopt_array($ch, [CURLOPT_RETURNTRANSFER => true, CURLOPT_TIMEOUT => 1, CURLOPT_CONNECTTIMEOUT => 1]);
    $raw = curl_exec($ch);
    curl_close($ch);
    $j = $raw ? json_decode($raw, true) : null;

    try {
        if ($j && isset($j['state'])) {
            if (!$wasOnline) { ev($pdo, 'Robot connected'); $wasOnline = true; echo "robot online\n"; }

            $pdo->prepare('UPDATE robot_status SET state=?, room=?, last_junction=?, battery=?, locked=?, item=?, obstacle=?, updated_at=NOW() WHERE id=1')
                ->execute([$j['state'], $j['room'] ?? null, $j['lastJunction'] ?? null, $j['battery'] ?? null,
                           (int)($j['locked'] ?? 0), (int)($j['item'] ?? 0), (int)($j['obstacle'] ?? 0)]);

            foreach ($j['alerts'] ?? [] as $a) {
                $pdo->prepare('INSERT INTO alerts (code, detail) VALUES (?, ?)')->execute([$a['code'] ?? '?', $a['detail'] ?? '']);
                ev($pdo, 'Alert: ' . ($a['code'] ?? '?') . ' ' . ($a['detail'] ?? ''));
            }
            foreach ($j['events'] ?? [] as $e) ev($pdo, $e);

            // Trip finished: mark the queue entry
            if (!in_array($prev, ['IDLE', 'OFFLINE', 'FAULT'], true) && $j['state'] === 'IDLE') {
                $res = !empty($j['item']) ? 'Failed' : 'Delivered';
                $pdo->prepare("UPDATE queue SET status = ? WHERE status = 'In transit'")->execute([$res]);
            }
            $prev = $j['state'];
        } else {
            if ($wasOnline) {
                ev($pdo, 'Robot disconnected'); $wasOnline = false; echo "robot offline\n";
                $pdo->exec("UPDATE robot_status SET state='OFFLINE' WHERE id=1");
            }
            $prev = 'OFFLINE';
        }
    } catch (PDOException $e) { echo 'DB error: ' . $e->getMessage() . "\n"; }

    sleep(1);
}
