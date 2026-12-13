<?php
// Login page (UC-01): username + password, 3 failed attempts lock the account for 5 minutes (FR-02).
session_start();
require 'db.php';

$error = '';

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $username = trim($_POST['username'] ?? '');
    $password = $_POST['password'] ?? '';

    // is_locked is calculated by MySQL so PHP and MySQL clocks can't disagree
    $stmt = $pdo->prepare(
        'SELECT *, (locked_until IS NOT NULL AND locked_until > NOW()) AS is_locked
         FROM users WHERE username = ?'
    );
    $stmt->execute([$username]);
    $user = $stmt->fetch(PDO::FETCH_ASSOC);

    if (!$user) {
        $error = 'Invalid username or password.';

    } elseif ($user['is_locked']) {
        $error = 'Account locked, try again later.';

    } elseif (hash_equals($user['password'], $password)) {
        $pdo->prepare('UPDATE users SET failed_attempts = 0, locked_until = NULL WHERE id = ?')
            ->execute([$user['id']]);
        $_SESSION['user_id']  = $user['id'];
        $_SESSION['username'] = $user['username'];
        $_SESSION['role']     = $user['role'];
        $pdo->prepare('INSERT INTO event_log (message) VALUES (?)')
            ->execute(['Login: ' . $user['username']]);

        header('Location: ' . ($user['role'] === 'admin' ? 'status.php' : 'dispatch.php'));
        exit;

    } else {
        $failed = $user['failed_attempts'] + 1;

        if ($failed >= 3) {
            // FR-02: lock 5 minutes, raise security alert, log it
            $pdo->prepare('UPDATE users SET failed_attempts = 0,
                           locked_until = DATE_ADD(NOW(), INTERVAL 5 MINUTE) WHERE id = ?')
                ->execute([$user['id']]);
            $pdo->prepare('INSERT INTO alerts (code, detail) VALUES (?, ?)')
                ->execute(['LOGIN_LOCKOUT', 'Account locked: ' . $user['username']]);
            $pdo->prepare('INSERT INTO event_log (message) VALUES (?)')
                ->execute(['Lockout: ' . $user['username']]);
            $error = 'Account locked, try again later.';
        } else {
            $pdo->prepare('UPDATE users SET failed_attempts = ? WHERE id = ?')
                ->execute([$failed, $user['id']]);
            $error = 'Invalid username or password. Attempts left: ' . (3 - $failed);
        }
    }
}
?>
<!DOCTYPE html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sign in - Delivery Robot</title><link rel="stylesheet" href="style.css"></head>
<body class="login"><main class="login-card">
  <div class="logo">Delivery Robot</div>
  <p>Sign in to send and track deliveries.</p>
  <?php if ($error): ?><div class="msg bad"><?= htmlspecialchars($error) ?></div><?php endif; ?>
  <form method="post">
    <label for="u">Username</label><input id="u" name="username" required autofocus>
    <label for="p">Password</label><input id="p" type="password" name="password" required>
    <button>Sign in</button>
  </form>
</main></body></html>
