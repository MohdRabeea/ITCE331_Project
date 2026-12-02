<?php
// Fake robot. Run:  C:\xampp\php\php.exe -S 0.0.0.0:8080 fake_robot.php
const FILE = __DIR__ . '/fake_state.json';
const DURATION = ['DELIVERING' => 10, 'ARRIVED' => 10, 'RETURNING' => 10];

function load() {
    if (!file_exists(FILE)) {
        return ['state' => 'IDLE', 'phase_start' => time(), 'room' => null,
                'locked' => true, 'item' => false, 'paused' => false,
                'paused_at' => 0, 'alerts' => [], 'events' => []];
    }
    return json_decode(file_get_contents(FILE), true);
}
function save($s) { file_put_contents(FILE, json_encode($s)); }
function setState(&$s, $new, $event) {
    $s['state'] = $new; $s['phase_start'] = time(); $s['events'][] = $event;
}
function tick(&$s) {
    if ($s['paused'] || !isset(DURATION[$s['state']])) return;
    if (time() - $s['phase_start'] < DURATION[$s['state']]) return;
    if ($s['state'] === 'DELIVERING') {
        setState($s, 'ARRIVED', 'Arrived at room ' . $s['room']);
    } elseif ($s['state'] === 'ARRIVED') {
        $s['item'] = false;
        $s['events'][] = 'Delivery successful, room ' . $s['room'];
        setState($s, 'RETURNING', 'Returning to station');
    } elseif ($s['state'] === 'RETURNING') {
        $s['room'] = null;
        setState($s, 'IDLE', 'Back at station');
    }
}

header('Content-Type: application/json');
$path   = parse_url($_SERVER['REQUEST_URI'], PHP_URL_PATH);
$method = $_SERVER['REQUEST_METHOD'];
$s = load();
tick($s);

if ($path === '/status' && $method === 'GET') {
    $elapsed  = time() - $s['phase_start'];
    $junction = ($s['state'] === 'DELIVERING') ? min(2, intdiv($elapsed, 4)) : 0;
    echo json_encode([
        'state' => $s['paused'] ? 'FAULT' : $s['state'], 'room' => $s['room'],
        'lastJunction' => $junction, 'battery' => 78, 'locked' => $s['locked'],
        'item' => $s['item'], 'obstacle' => false,
        'alerts' => $s['alerts'], 'events' => $s['events'],
    ]);
    $s['alerts'] = []; $s['events'] = [];
    save($s);

} elseif ($path === '/cmd' && $method === 'POST') {
    $cmd  = json_decode(file_get_contents('php://input'), true) ?: [];
    $type = $cmd['type'] ?? '';
    $ok = true; $error = null;

    if ($type === 'unlock') {
        if ($s['state'] !== 'IDLE') { $ok = false; $error = 'BUSY'; }
        else { $s['locked'] = false; $s['events'][] = 'Compartment unlocked'; }

    } elseif ($type === 'dispatch') {
        $room = $cmd['room'] ?? ''; $pin = $cmd['pin'] ?? '';
        if ($s['state'] !== 'IDLE') { $ok = false; $error = 'BUSY'; }
        elseif (!preg_match('/^\d{4}$/', $pin) || $room === '') { $ok = false; $error = 'BAD_REQUEST'; }
        else {
            $s['room'] = $room; $s['item'] = true; $s['locked'] = true;
            setState($s, 'DELIVERING', 'Departed for room ' . $room);
        }

    } elseif ($type === 'stop') {
        $s['paused'] = true; $s['paused_at'] = time(); $s['events'][] = 'Stopped by administrator';

    } elseif ($type === 'resume') {
        if ($s['paused']) {
            $s['phase_start'] += time() - $s['paused_at'];
            $s['paused'] = false; $s['events'][] = 'Resumed by administrator';
        }

    } elseif ($type === 'cancel') {
        if ($s['state'] === 'DELIVERING' || $s['state'] === 'ARRIVED') {
            setState($s, 'RETURNING', 'Delivery cancelled, returning');
        } elseif ($s['state'] === 'IDLE') {
            $s['locked'] = true; $s['events'][] = 'Dispatch cancelled';
        } else { $ok = false; $error = 'BUSY'; }

    } else { $ok = false; $error = 'UNKNOWN_COMMAND'; }

    save($s);
    echo json_encode($ok ? ['ok' => true] : ['ok' => false, 'error' => $error]);

} elseif ($path === '/fake/alert') {
    $s['alerts'][] = ['code' => 'WRONG_PIN', 'detail' => '3 attempts'];
    save($s);
    echo json_encode(['ok' => true]);

} else {
    http_response_code(404);
    echo json_encode(['ok' => false, 'error' => 'NOT_FOUND']);
}
