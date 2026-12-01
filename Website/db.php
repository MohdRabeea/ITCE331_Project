<?php
// XAMPP default: user "root", empty password
$pdo = new PDO(
    'mysql:host=localhost;dbname=delivery_robot;charset=utf8mb4',
    'root',
    '',
    [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]
);
