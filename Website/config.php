<?php
// Robot address. Real robot: http://192.168.4.1   Fake robot: http://localhost:8080
const ROBOT_URL = 'http://192.168.4.1';
function robot_cmd(array $cmd): array {
    $ch = curl_init(ROBOT_URL . '/cmd');
    curl_setopt_array($ch, [
        CURLOPT_POST => true,
        CURLOPT_POSTFIELDS => json_encode($cmd),
        CURLOPT_HTTPHEADER => ['Content-Type: application/json'],
        CURLOPT_RETURNTRANSFER => true,
        CURLOPT_TIMEOUT => 2,
        CURLOPT_CONNECTTIMEOUT => 1,
    ]);
    $raw = curl_exec($ch);
    curl_close($ch);
    $j = $raw ? json_decode($raw, true) : null;
    return $j ?: ['ok' => false, 'error' => 'ROBOT_UNREACHABLE'];
}
