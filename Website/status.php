<?php
require 'auth.php'; require 'layout.php'; need('admin');
$msg = '';
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $c = $_POST['cmd'] ?? '';
    if (in_array($c, ['stop', 'resume', 'cancel', 'unlock'], true)) {   // FR-13, FR-32, FR-33
        $r = robot_cmd(['type' => $c]);
        log_event("Admin command: $c (" . (!empty($r['ok']) ? 'ok' : 'failed') . ')');
        $msg = result_msg($r);
    }
}
page_head('Robot status');
if ($msg) flash($msg);
?>
<div class="card"><iframe class="frame" src="status_panel.php"></iframe></div>
<div class="card"><h3>Robot controls</h3>
  <form method="post" class="actions">
    <button class="red" name="cmd" value="stop">Stop robot</button>
    <button name="cmd" value="resume">Resume</button>
    <button class="red" name="cmd" value="cancel">Cancel delivery</button>
    <button class="grey" name="cmd" value="unlock">Unlock compartment (override)</button>
  </form>
  <p class="note">After an emergency stop, release the button on the robot first, then click Resume. A cancelled trip returns the robot to its station with the item locked inside.</p>
</div>
<?php page_foot();
